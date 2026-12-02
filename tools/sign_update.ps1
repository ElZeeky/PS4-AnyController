param(
    [Parameter(Mandatory)] [string]$Payload,
    [Parameter(Mandatory)] [string]$PrivateKey,
    [Parameter(Mandatory)] [uint32]$Sequence,
    [Parameter(Mandatory)] [string]$Output,
    [string]$OpenSsl = 'openssl'
)
$ErrorActionPreference = 'Stop'
if (!$Sequence) { throw 'Sequence must be greater than zero.' }

$payloadFile = Get-Item -LiteralPath $Payload
$key = (Resolve-Path -LiteralPath $PrivateKey).Path
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ($payloadFile.Length -lt 64 -or $payloadFile.Length -gt 1048576) { throw 'Unexpected payload size.' }
$elf = [IO.File]::ReadAllBytes($payloadFile.FullName)
if ($elf.Length -lt 64 -or $elf.Length -gt 1048576 -or
    [BitConverter]::ToString($elf,0,7) -ne '7F-45-4C-46-02-01-01' -or
    [BitConverter]::ToString($elf,16,4) -ne '03-00-3E-00') {
    throw 'Expected a little-endian x86-64 ELF of type ET_DYN.'
}

$temporary = Join-Path ([IO.Path]::GetDirectoryName($destination)) ('.xcp-' + [Guid]::NewGuid().ToString('N'))
$publicFile = "$temporary.der"
$message = "$temporary.msg"
$signature = "$temporary.sig"
try {
    & $OpenSsl pkey -in $key -pubout -outform DER -out $publicFile
    if ($LASTEXITCODE -ne 0) { throw 'Could not export the public key.' }
    $der = [IO.File]::ReadAllBytes($publicFile)
    if ($der.Length -ne 44 -or [BitConverter]::ToString($der,0,12) -ne '30-2A-30-05-06-03-2B-65-70-03-21-00') {
        throw 'The signing key must be Ed25519.'
    }
    $header = [Text.Encoding]::ASCII.GetBytes("XCPUPD1`n")
    $stream = [IO.File]::Open($message,[IO.FileMode]::CreateNew)
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $writer.Write($header)
        $writer.Write($Sequence)
        $writer.Write([uint32]$elf.Length)
        $writer.Write($elf)
    } finally { $writer.Dispose() }

    & $OpenSsl pkeyutl -sign -rawin -inkey $key -in $message -out $signature
    if ($LASTEXITCODE -ne 0) { throw 'Update signing failed.' }
    $signed = [IO.File]::ReadAllBytes($signature)
    if ($signed.Length -ne 64) { throw 'Unexpected Ed25519 signature size.' }
    $stream = [IO.File]::Open($message,[IO.FileMode]::Append)
    try { $stream.Write($signed,0,$signed.Length) } finally { $stream.Dispose() }
    [IO.File]::Move($message,$destination)
    $public = [BitConverter]::ToString($der,12,32).Replace('-','').ToLowerInvariant()
    Write-Output "Signed release $Sequence to $destination"
    Write-Output "Build Companion with -UpdatePublicKey $public"
} finally {
    foreach ($file in @($publicFile,$message,$signature)) {
        if ([IO.File]::Exists($file)) { [IO.File]::Delete($file) }
    }
}
