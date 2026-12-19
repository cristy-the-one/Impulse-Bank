<#
.SYNOPSIS
Stages the signed Windows x64 Streamline SDK under build/sdk/streamline.
.DESCRIPTION
The default download is cached in build/sdk. Pass -Archive to use an existing
ZIP offline. Re-running refreshes the extracted vendor files in this directory.
Use -VerifyOnly to check a local archive without downloading or extracting.
#>
[CmdletBinding()]
param(
    [string] $Archive,
    [switch] $VerifyOnly
)

$ErrorActionPreference = 'Stop'
$version = 'v2.14.16'
$filename = "streamline-sdk-$version.zip"
$url = "https://github.com/NVIDIA-RTX/Streamline/releases/download/$version/$filename"
# Digest published for the x64 asset on the NVIDIA-RTX/Streamline GitHub release.
$expected = '32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b'
$cache = Join-Path (Split-Path -Parent $PSScriptRoot) 'build/sdk'
$root = Join-Path $cache 'streamline'

if (-not $Archive) {
    $Archive = Join-Path $cache $filename
    if (-not $VerifyOnly -and -not (Test-Path -LiteralPath $Archive -PathType Leaf)) {
        New-Item -ItemType Directory -Force -Path $cache | Out-Null
        Write-Host "Downloading $url"
        curl.exe --fail --location --proto '=https' --retry 2 --output $Archive $url
        if ($LASTEXITCODE -ne 0) {
            throw "Could not download $filename. Check for an incomplete file at $Archive before retrying."
        }
    }
}

$digest = (Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash
if ($digest -ne $expected) {
    throw "Invalid Streamline SDK archive at $Archive. Expected SHA-256 $expected, found $digest."
}
Write-Host "Verified NVIDIA Streamline $version (x64)"
if ($VerifyOnly) { return }

$ProgressPreference = 'SilentlyContinue'
Expand-Archive -LiteralPath $Archive -DestinationPath $root -Force
Write-Host "SDK ready at $root. Reconfigure CMake to pick up the SDK."
