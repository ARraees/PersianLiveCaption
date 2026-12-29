param(
    [string]$ObsRoot = "C:\Program Files\obs-studio",
    [string]$DistDir = (Join-Path $PSScriptRoot "..\build\dist")
)

$ErrorActionPreference = "Stop"

$DistDir = [System.IO.Path]::GetFullPath($DistDir)
$ObsRoot = [System.IO.Path]::GetFullPath($ObsRoot)

$dll = Join-Path $DistDir "obs-plugins\64bit\PersianLiveCaption.dll"
$models = Join-Path $DistDir "data\obs-plugins\PersianLiveCaption\models"
$asr = Join-Path $models "en-fa.tzf"
$vad = Join-Path $models "silero_vad.onnx"

foreach ($path in @($dll, $asr, $vad)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing staged artifact: $path. Run 'cmake --build build --config Release' first."
    }
}

$obsExe = Join-Path $ObsRoot "bin\64bit\obs64.exe"
if (-not (Test-Path -LiteralPath $obsExe -PathType Leaf)) {
    throw "Not an OBS Studio x64 installation (obs64.exe not found): $ObsRoot"
}

$destDll = Join-Path $ObsRoot "obs-plugins\64bit\PersianLiveCaption.dll"
$destData = Join-Path $ObsRoot "data\obs-plugins\PersianLiveCaption\models"

try {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destDll) | Out-Null
    New-Item -ItemType Directory -Force -Path $destData | Out-Null
    Copy-Item -LiteralPath $dll -Destination $destDll -Force
    Copy-Item -LiteralPath $asr -Destination (Join-Path $destData "en-fa.tzf") -Force
    Copy-Item -LiteralPath $vad -Destination (Join-Path $destData "silero_vad.onnx") -Force
} catch [System.UnauthorizedAccessException] {
    throw "Access denied writing to '$ObsRoot'. Run PowerShell as Administrator or pass a writable -ObsRoot."
}

Write-Host "Installed PersianLiveCaption:"
Write-Host "  $destDll"
Write-Host "  $(Join-Path $destData 'en-fa.tzf')"
Write-Host "  $(Join-Path $destData 'silero_vad.onnx')"
Write-Host "Restart OBS Studio to load the plugin."
