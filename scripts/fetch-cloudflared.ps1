$ErrorActionPreference = "Stop"

$version = "2026.12.0"
$expectedSha256 = "d0e5ea55d46d0d28e5b55029f5a960b08751594634eb75e43652aeeb0082bcba"
$root = Split-Path -Parent $PSScriptRoot
$targetDirectory = Join-Path $root "runtime\tunnel"
$target = Join-Path $targetDirectory "cloudflared.exe"

function Get-Sha256Hex([string]$Path) {
    $stream = [System.IO.File]::OpenRead($Path)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $bytes = $sha.ComputeHash($stream)
        return ([System.BitConverter]::ToString($bytes) -replace "-", "").ToLowerInvariant()
    } finally {
        $sha.Dispose()
        $stream.Dispose()
    }
}

if (Test-Path -LiteralPath $target) {
    $currentHash = Get-Sha256Hex $target
    if ($currentHash -eq $expectedSha256) {
        Write-Output "cloudflared $version already present."
        exit 0
    }
}

New-Item -ItemType Directory -Force -Path $targetDirectory | Out-Null
$url = "https://github.com/cloudflare/cloudflared/releases/download/$version/cloudflared-windows-amd64.exe"
$download = "$target.download"

Invoke-WebRequest -Uri $url -OutFile $download
$actualHash = Get-Sha256Hex $download
if ($actualHash -ne $expectedSha256) {
    Remove-Item -LiteralPath $download -Force
    throw "cloudflared SHA-256 verification failed."
}

Move-Item -LiteralPath $download -Destination $target -Force
Write-Output "cloudflared $version downloaded and verified."
