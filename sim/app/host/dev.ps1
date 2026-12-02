<#
 app/host/dev.ps1 - the fast UI loop on Windows. No PS4, no install, no pkg.

   .\app\host\dev.ps1                      open the simulator window, rebuild + relaunch on every save
   .\app\host\dev.ps1 -Go diagnostics      after each relaunch, jump straight to a screen
   .\app\host\dev.ps1 -Once                build and run once, no watching
   .\app\host\dev.ps1 -Reset               recreate the fake console disk (app\host\sandbox) first
   .\app\host\dev.ps1 -Players 2           pretend a second user is signed in

 Needs only zig, which the project already uses (.tools\zig\zig.exe, or `zig` on PATH).
 Edit app\rebuild\*.c, app\src\gfx.c or app\src\theme.h, save, and the window reopens
 on the screen you named in about a second.
#>
param(
    [ValidateSet('', 'diagnostics', 'controllers', 'tester', 'support', 'settings', 'installation')]
    [string]$Go = '',
    [switch]$Once,
    [switch]$BuildOnly,
    [switch]$Headless,
    [switch]$Reset,
    [int]$Players = 1
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$hostDir = 'sim/app/host'
Set-Location $root

$zig = if ($env:ZIG) { $env:ZIG } elseif (Test-Path '.tools/zig/zig.exe') { (Resolve-Path '.tools/zig/zig.exe').Path } else { 'zig' }
$out = Join-Path $root 'build/sim'
$sandbox = Join-Path $out 'sandbox'
New-Item -ItemType Directory -Force $out | Out-Null

function Reset-Sandbox {
    if (Test-Path -LiteralPath $sandbox) {
        $target = Get-Item -LiteralPath $sandbox -Force
        $expected = Join-Path (Resolve-Path -LiteralPath $out).Path 'sandbox'
        if ($target.FullName -ne $expected -or
            ($target.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Unexpected simulator sandbox: $($target.FullName)"
        }
        Remove-Item -LiteralPath $target.FullName -Recurse -Force
    }
    New-Item -ItemType Directory -Force $sandbox | Out-Null
    Copy-Item -Recurse 'app/tests/fixture/data' "$sandbox/data"
    $bundle = "$sandbox/app0/assets/payload"
    $installed = "$sandbox/data/payloads"
    New-Item -ItemType Directory -Force $bundle,$installed | Out-Null
    $fixture = Get-Content -Raw 'app/tests/fixture/app0/assets/payload/AnyController.fixture'
    [IO.File]::WriteAllBytes("$bundle/AnyController.elf",[Convert]::FromBase64String($fixture))
    Copy-Item -LiteralPath "$bundle/AnyController.elf" -Destination $installed
    (Get-Item "$sandbox/data/AnyController.status").LastWriteTime = Get-Date
    Write-Host 'sandbox reset' -ForegroundColor DarkGray
}
if ($Reset -or -not (Test-Path $sandbox)) { Reset-Sandbox }

$keyFile = "$out/update_key.h"
if (-not (Test-Path $keyFile)) {
    "#define XCP_UPDATE_KEY_PROVISIONED 0`nstatic const unsigned char xcp_update_public_key[32] = {0};`n" | Set-Content -Encoding ascii $keyFile
}

# Each Go target is a short script of button presses from the home screen.
$scripts = @{
    diagnostics  = "wait 20`ntap CROSS"
    controllers  = "wait 20`ntap DOWN"
    tester       = "wait 20`ntap DOWN`ntap CROSS"
    support      = "wait 20`ntap DOWN`ntap DOWN`ntap CROSS"
    settings     = "wait 20`ntap DOWN`ntap DOWN`ntap DOWN`ntap CROSS"
    installation = "wait 20`ntap DOWN`ntap DOWN`ntap DOWN`ntap DOWN`ntap CROSS"
}

$flags = @(
    '-target', 'x86_64-windows-gnu', '-O1', '-std=gnu11', '-DXCP_HOST_SIM=1',
    '-Wno-unused-function', '-Wno-unused-variable', '-Wno-sign-compare', '-Wno-date-time',
    "-I$hostDir/shim", "-I$hostDir", '-Iapp/src', '-Icore/include', "-I$out", '-Iapp/rebuild',
    '-Ithird_party/Monocypher/src', '-Ithird_party/Monocypher/src/optional'
)
$appSources = 'app/rebuild/main.c', 'app/rebuild/editor.c', 'app/rebuild/install.c', 'app/rebuild/autorun.c',
              'app/rebuild/transport.c', 'app/rebuild/update_verify.c', 'app/rebuild/update_http.c', 'core/src/settings.c'
$backend = if ($Headless) { 'headless' } else { 'win32' }
$binary = if ($Headless) { "$out/companion-sim-headless.exe" } else { "$out/companion-sim.exe" }
$hostSources = 'app/src/gfx.c', 'app/src/sha256.c', 'third_party/Monocypher/src/monocypher.c',
               'third_party/Monocypher/src/optional/monocypher-ed25519.c',
               "$hostDir/host_orbis.c", "$hostDir/host_fs.c", "$hostDir/sim_stubs.c", "$hostDir/backend_$backend.c"

# Objects are cached by timestamp, so a one-file edit recompiles one file.
function Build {
    $objs = @()
    foreach ($src in $appSources + $hostSources) {
        $obj = Join-Path $out (($src -replace '[\\/]', '_') + '.o')
        $objs += $obj
        $newest = (Get-Item $src).LastWriteTime
        foreach ($h in Get-ChildItem 'app/src','app/rebuild',$hostDir,'core/include/xcp' -Recurse -Filter '*.h') {
            if ($h.LastWriteTime -gt $newest) { $newest = $h.LastWriteTime }
        }
        if ((Test-Path $obj) -and (Get-Item $obj).LastWriteTime -ge $newest) { continue }
        $extra = @()
        if ($appSources -contains $src) { $extra = @('-include', "$hostDir/host_redirect.h") }
        & $zig cc @flags @extra -c $src -o $obj
        if ($LASTEXITCODE -ne 0) { return $false }
    }
    & $zig cc -target x86_64-windows-gnu @objs -lgdi32 -luser32 -lwinmm -o $binary
    return ($LASTEXITCODE -eq 0)
}

function Stamp {
    ((Get-ChildItem 'app/rebuild', 'app/src', $hostDir, 'core/src', 'core/include' -Recurse -Include *.c, *.h |
        Where-Object { $_.Name -ne 'font_data.h' -and $_.FullName -notmatch 'sandbox' } |
        Measure-Object -Property LastWriteTimeUtc -Maximum).Maximum).Ticks
}

if ($BuildOnly) {
    if (-not (Build)) { throw 'Simulator build failed' }
    return
}

$env:XCP_HOST_ROOT = $sandbox
$env:XCP_SIM_PLAYERS = "$Players"
if ($Headless) {
    if ($Go) { throw 'Use -Go with the interactive simulator only' }
    New-Item -ItemType Directory -Force "$out/shots" | Out-Null
    $env:XCP_SIM_SCRIPT = Join-Path $PSScriptRoot 'scripts/all-screens.txt'
    if (-not (Build)) { throw 'Simulator build failed' }
    & $binary
    if ($LASTEXITCODE -ne 0) { throw "Simulator exited with code $LASTEXITCODE" }
    return
}

$scriptFile = "$out/go.txt"
if ($Go) { $scripts[$Go] | Set-Content -Encoding ascii $scriptFile; $env:XCP_SIM_SCRIPT = $scriptFile }
else { Remove-Item Env:XCP_SIM_SCRIPT -ErrorAction SilentlyContinue }

Write-Host @'
Keys: arrows D-pad | Enter/Z Cross | Backspace/X Circle | C Square | V Triangle | Q/E L1/R1
      1/3 L2/R2 | F/G L3/R3 | Tab Options | WASD left stick | IJKL right stick (an Xbox pad works too)
      Tab+Backspace leaves the app.
'@ -ForegroundColor DarkGray

$proc = $null
$seen = 0
while ($true) {
    $stamp = Stamp
    if ($stamp -ne $seen -or ($proc -and $proc.HasExited -and -not $Once)) {
        if ($stamp -ne $seen) {
            $seen = $stamp
            if ($proc -and -not $proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
            Write-Host "building..." -ForegroundColor Cyan
            $sw = [Diagnostics.Stopwatch]::StartNew()
            if (Build) {
                Write-Host ("built in {0:n1}s" -f $sw.Elapsed.TotalSeconds) -ForegroundColor Green
                $proc = Start-Process -FilePath "$out/companion-sim.exe" -PassThru -WorkingDirectory $root
            } else {
                Write-Host 'build failed - fix the error above and save again' -ForegroundColor Red
                $proc = $null
            }
            if ($Once) { if ($proc) { $proc.WaitForExit() }; break }
        }
    }
    Start-Sleep -Milliseconds 400
}
