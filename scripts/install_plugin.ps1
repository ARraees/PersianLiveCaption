param(
    [string]$ObsRoot = "C:\Program Files\obs-studio",
    [string]$DistDir = (Join-Path $PSScriptRoot "..\build_x64\dist")
)

$ErrorActionPreference = "Stop"

$DistDir = [System.IO.Path]::GetFullPath($DistDir)
$ObsRoot = [System.IO.Path]::GetFullPath($ObsRoot)

$dll = Join-Path $DistDir "obs-plugins\64bit\PersianLiveCaption.dll"
$data = Join-Path $DistDir "data\obs-plugins\PersianLiveCaption"
$asr = Join-Path $data "models\en-fa.tzf"
$vad = Join-Path $data "models\silero_vad.onnx"
$license = Join-Path $data "LICENSE"
$notices = Join-Path $data "THIRD_PARTY_NOTICES.txt"

foreach ($path in @($dll, $asr, $vad, $license, $notices)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing staged artifact: $path. Run 'cmake --build --preset windows-x64' first."
    }
}

$obsExe = Join-Path $ObsRoot "bin\64bit\obs64.exe"
if (-not (Test-Path -LiteralPath $obsExe -PathType Leaf)) {
    throw "Not an OBS Studio x64 installation (obs64.exe not found): $ObsRoot"
}

$destDll = Join-Path $ObsRoot "obs-plugins\64bit\PersianLiveCaption.dll"
$destData = Join-Path $ObsRoot "data\obs-plugins\PersianLiveCaption"

try {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destDll) | Out-Null
    New-Item -ItemType Directory -Force -Path $destData | Out-Null
    Copy-Item -LiteralPath $dll -Destination $destDll -Force
    Copy-Item -Path (Join-Path $data "*") -Destination $destData -Recurse -Force
} catch [System.UnauthorizedAccessException] {
    throw "Access denied writing to '$ObsRoot'. Run PowerShell as Administrator or pass a writable -ObsRoot."
}

Write-Host "Installed PersianLiveCaption:"
Write-Host "  $destDll"
Write-Host "  $destData"
Write-Host "Restart OBS Studio to load the plugin."
