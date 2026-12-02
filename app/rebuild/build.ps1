param([string]$PayloadPath, [string]$UpdatePublicKey)
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$toolchain = if ($env:OO_PS4_TOOLCHAIN) {
    $env:OO_PS4_TOOLCHAIN
} else {
    Join-Path $root '.tools/oo/OpenOrbis/PS4Toolchain'
}
$zig = if ($env:ZIG) { $env:ZIG } else { Join-Path $root '.tools/zig/zig.exe' }
$compiler = if ($env:XCP_CLANG) { $env:XCP_CLANG } else { $zig }
$compilerArgs = if ($env:XCP_CLANG) { @() } else { @('cc') }
$linker = if ($env:XCP_LLD) { $env:XCP_LLD } else { $zig }
$linkerArgs = if ($env:XCP_LLD) { @() } else { @('ld.lld') }
$output = Join-Path $root 'build/companion-rebuild'
$stage = Join-Path $output 'pkg'
$titleId = 'XCPP00002'
$contentId = "UP9000-${titleId}_00-ANYCONTROLLER000"

function Invoke-Checked($program, $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE" }
}

New-Item -ItemType Directory -Force $output, "$stage/sce_sys", "$stage/sce_module" | Out-Null
$crypto = Join-Path $root 'third_party/Monocypher/src'
$keyBytes = '0'
$keyProvisioned = 0
if ($UpdatePublicKey) {
    if ($UpdatePublicKey -notmatch '\A[0-9a-fA-F]{64}\z' -or $UpdatePublicKey -match '\A0{64}\z') {
        throw 'UpdatePublicKey must be a nonzero raw Ed25519 public key in hex.'
    }
    $keyProvisioned = 1
    $keyBytes = ([regex]::Matches($UpdatePublicKey, '..') | ForEach-Object { '0x' + $_.Value }) -join ','
}
[IO.File]::WriteAllText("$output/update_key.h",
    "#define XCP_UPDATE_KEY_PROVISIONED $keyProvisioned`nstatic const unsigned char xcp_update_public_key[32] = {$keyBytes};`n")
$flags = @(
    '--target=x86_64-freestanding', '-nostdinc',
    '-isystem', "$toolchain/include", '-isystem', "$toolchain/include/orbis/_types",
    '-fshort-wchar', '-fPIC', '-funwind-tables', '-fno-stack-protector',
    '-O2', '-Wall', '-Wextra', '-std=gnu11', '-Wno-sign-compare',
    '-DORBIS=1', '-D__ORBIS__=1', '-DPS4=1', '-DOO=1', '-DPS4_APP=1',
    '-D__BSD_VISIBLE=1', '-D_BSD_SOURCE=1', "-I$root/app/src", "-I$root/core/include",
    "-I$output", "-I$crypto", "-I$crypto/optional"
)
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/main.c", '-o', "$output/main.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$root/app/src/gfx.c", '-o', "$output/gfx.o"))

Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$root/app/src/sha256.c", '-o', "$output/sha256.o"))
$libraries = @('libc.a', 'libkernel.so', 'libSceVideoOut.so', 'libScePad.so', 'libSceUserService.so', 'libSceSystemService.so', 'libSceSysmodule.so', 'libSceNet.so', 'libSceHttp.so', 'libSceSsl.so')
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/transport.c", '-o', "$output/transport.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/editor.c", '-o', "$output/editor.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/install.c", '-o', "$output/install.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/autorun.c", '-o', "$output/autorun.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/update_verify.c", '-o', "$output/update_verify.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/update_net.c", '-o', "$output/update_net.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$PSScriptRoot/update_http.c", '-o', "$output/update_http.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$crypto/monocypher.c", '-o', "$output/monocypher.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$crypto/optional/monocypher-ed25519.c", '-o', "$output/monocypher-ed25519.o"))
Invoke-Checked $compiler ($compilerArgs + $flags + @('-c', "$root/core/src/settings.c", '-o', "$output/settings.o"))
$libraries = @($libraries | ForEach-Object { "$toolchain/lib/$_" })
$elf = Join-Path $output 'companion.elf'
Invoke-Checked $linker ($linkerArgs + @(
    '-m', 'elf_x86_64', '-pie', "--script=$toolchain/link.x", '--eh-frame-hdr',
    "$toolchain/lib/crt1.o", "$output/main.o", "$output/gfx.o", "$output/sha256.o", "$output/editor.o", "$output/settings.o", "$output/transport.o", "$output/install.o", "$output/autorun.o",
    "$output/update_verify.o", "$output/update_net.o", "$output/update_http.o", "$output/monocypher.o", "$output/monocypher-ed25519.o"
) + $libraries + @('-o', $elf))

$env:OO_PS4_TOOLCHAIN = $toolchain
Invoke-Checked "$toolchain/bin/windows/create-fself.exe" @(
    '-in', $elf, '-out', "$output/companion.oelf", '-eboot', "$stage/eboot.bin",
    '-paid', '0x3800000000000011'
)

# Reuse the current package's artwork, metadata and runtime modules.
Copy-Item "$root/app/sce_sys/icon0.png", "$root/app/sce_sys/pic0.png" "$stage/sce_sys"
Copy-Item "$toolchain/samples/hello_world/sce_module/libc.prx",
          "$toolchain/samples/hello_world/sce_module/libSceFios2.prx" "$stage/sce_module"

$sfo = [IO.File]::ReadAllBytes("$root/app/sce_sys/param.sfo")
$encoding = [Text.Encoding]::ASCII
$keys = [BitConverter]::ToInt32($sfo, 8)
$values = [BitConverter]::ToInt32($sfo, 12)
$count = [BitConverter]::ToInt32($sfo, 16)
$metadata = @{ TITLE_ID = $titleId; CONTENT_ID = $contentId; TITLE = 'AnyController Companion'; APP_VER = '01.02'; VERSION = '01.02' }
for ($index = 0; $index -lt $count; $index++) {
    $entry = 20 + 16 * $index
    $keyStart = $keys + [BitConverter]::ToUInt16($sfo, $entry)
    $keyEnd = [Array]::IndexOf($sfo, [byte]0, $keyStart)
    $key = $encoding.GetString($sfo, $keyStart, $keyEnd - $keyStart)
    if ($metadata.ContainsKey($key)) {
        $bytes = $encoding.GetBytes($metadata[$key] + [char]0)
        $capacity = [BitConverter]::ToInt32($sfo, $entry + 8)
        $start = $values + [BitConverter]::ToInt32($sfo, $entry + 12)
        if ($bytes.Length -gt $capacity) { throw "SFO field too long: $key" }
        [Array]::Clear($sfo, $start, $capacity)
        $bytes.CopyTo($sfo, $start)
        [BitConverter]::GetBytes($bytes.Length).CopyTo($sfo, $entry + 4)
    }
}
[IO.File]::WriteAllBytes("$stage/sce_sys/param.sfo", $sfo)

[xml]$project = Get-Content -Raw "$root/app/pkg.gp4"
$project.psproject.volume.package.content_id = $contentId
if ($PayloadPath) {
    New-Item -ItemType Directory -Force "$stage/assets/payload" | Out-Null
    Copy-Item -LiteralPath $PayloadPath -Destination "$stage/assets/payload/AnyController.elf"
} else {
    foreach ($node in $project.SelectNodes('//file[starts-with(@targ_path,"assets/")] | //dir[@targ_name="assets"]')) {
        $null = $node.ParentNode.RemoveChild($node)
    }
}
$project.Save("$stage/pkg.gp4")

$packer = "$toolchain/bin/windows/PkgTool.Core.dll"
Push-Location $stage
try {
    Invoke-Checked dotnet @('--roll-forward', 'LatestMajor', $packer, 'pkg_build', 'pkg.gp4', '.')
    Invoke-Checked dotnet @('--roll-forward', 'LatestMajor', $packer, 'pkg_validate', "$contentId.pkg")
} finally {
    Pop-Location
}
$package = Join-Path $output 'AnyController-Companion-Development.pkg'
Copy-Item "$stage/$contentId.pkg" $package
Write-Output $package
