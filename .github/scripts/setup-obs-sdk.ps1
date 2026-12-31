[CmdletBinding()]
param(
    [string]$Destination = ".ci",
    [string]$ObsVersion = "32.1.2",
    [string]$ObsZipSha256 = "8d97e4563bd8d22d03e63042aa7dccede1d555c9bd35ce8a9e5019b0d0201bf6"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$dest = [System.IO.Path]::GetFullPath($Destination)
$sourceDir = Join-Path $dest "obs-studio-src"
$portableDir = Join-Path $dest "obs-portable"

# Sparse checkout of the OBS source provides the libobs headers.
$obsHeader = Join-Path $sourceDir "libobs\obs.h"
if (-not (Test-Path -LiteralPath $obsHeader -PathType Leaf)) {
    if (Test-Path -LiteralPath $sourceDir) {
        Remove-Item -LiteralPath $sourceDir -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    & git clone --depth 1 --branch $ObsVersion --filter=blob:none --sparse `
        https://github.com/obsproject/obs-studio $sourceDir
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to clone OBS Studio $ObsVersion sources."
    }
    & git -C $sourceDir sparse-checkout set libobs
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to configure the OBS Studio sparse checkout."
    }
}

# Only obs.dll (for import library generation) and obs64.exe (for installer
# smoke tests) are needed from the release archive.
$obsDll = Join-Path $portableDir "bin\64bit\obs.dll"
$obsExe = Join-Path $portableDir "bin\64bit\obs64.exe"
if (-not (Test-Path -LiteralPath $obsDll -PathType Leaf) -or
    -not (Test-Path -LiteralPath $obsExe -PathType Leaf)) {
    $zipPath = Join-Path $dest "OBS-Studio-$ObsVersion-Windows-x64.zip"
    $url = "https://github.com/obsproject/obs-studio/releases/download/$ObsVersion/OBS-Studio-$ObsVersion-Windows-x64.zip"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Write-Host "Downloading $url"
    $downloaded = $false
    for ($attempt = 1; $attempt -le 3 -and -not $downloaded; $attempt++) {
        try {
            Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zipPath
            $downloaded = $true
        } catch {
            if ($attempt -eq 3) { throw }
            Write-Warning "Download attempt $attempt failed: $($_.Exception.Message)"
            Start-Sleep -Seconds (5 * $attempt)
        }
    }

    $actualHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zipPath).Hash.ToLowerInvariant()
    if ($actualHash -ne $ObsZipSha256.ToLowerInvariant()) {
        Remove-Item -LiteralPath $zipPath -Force -ErrorAction SilentlyContinue
        throw "OBS archive SHA-256 mismatch: expected $ObsZipSha256, got $actualHash"
    }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        foreach ($entryName in @("bin/64bit/obs.dll", "bin/64bit/obs64.exe")) {
            $entry = $archive.GetEntry($entryName)
            if (-not $entry) {
                throw "OBS archive does not contain $entryName"
            }
            $output = Join-Path $portableDir ($entryName -replace "/", "\")
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $output) | Out-Null
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $output, $true)
        }
    } finally {
        $archive.Dispose()
    }
    Remove-Item -LiteralPath $zipPath -Force
}

Write-Host "OBS SDK ready: headers=$sourceDir dll=$obsDll exe=$obsExe"
