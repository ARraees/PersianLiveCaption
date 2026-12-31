[CmdletBinding()]
param(
    [string]$DistDir = "",
    [string]$OutputDir = "",
    [string]$BuildSpecPath = ""
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Assert([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw "ASSERT FAILED: $Message" }
}

function New-PortableZip {
    param(
        [Parameter(Mandatory = $true)][string]$ZipPath,
        [Parameter(Mandatory = $true)][string]$SourceRoot,
        [Parameter(Mandatory = $true)][object[]]$Entries
    )

    if (Test-Path -LiteralPath $ZipPath) {
        Remove-Item -LiteralPath $ZipPath -Force
    }

    # Fixed timestamps keep the portable archives reproducible for identical
    # inputs. Entry names are sorted and always use forward slashes.
    $fixedTime = [DateTimeOffset]::new(2020, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
    $expected = New-Object System.Collections.Generic.List[string]
    $zip = [System.IO.Compression.ZipFile]::Open(
        $ZipPath, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($entry in ($Entries | Sort-Object Entry)) {
            $source = Join-Path $SourceRoot $entry.Source
            Assert (Test-Path -LiteralPath $source -PathType Leaf) "missing source file $source"
            $archiveEntry = $zip.CreateEntry(
                $entry.Entry, [System.IO.Compression.CompressionLevel]::Optimal)
            $archiveEntry.LastWriteTime = $fixedTime
            $input = [System.IO.File]::OpenRead($source)
            try {
                $output = $archiveEntry.Open()
                try {
                    $input.CopyTo($output)
                } finally {
                    $output.Dispose()
                }
            } finally {
                $input.Dispose()
            }
            $expected.Add($entry.Entry)
        }
    } finally {
        $zip.Dispose()
    }

    # Re-open the archive and verify the exact entry list.
    $zip = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        $actual = @($zip.Entries | ForEach-Object { $_.FullName })
    } finally {
        $zip.Dispose()
    }
    Assert ($actual.Count -eq $expected.Count) `
        "zip entry count mismatch in $ZipPath ($($actual.Count) != $($expected.Count))"
    for ($i = 0; $i -lt $expected.Count; $i++) {
        Assert ($actual[$i] -eq $expected[$i]) `
            "zip entry mismatch in ${ZipPath}: '$($actual[$i])' != '$($expected[$i])'"
    }
}

if ([string]::IsNullOrWhiteSpace($DistDir)) {
    $DistDir = Join-Path $PSScriptRoot "..\build_x64\dist"
}
if ([string]::IsNullOrWhiteSpace($BuildSpecPath)) {
    $BuildSpecPath = Join-Path $PSScriptRoot "..\buildspec.json"
}

$dist = (Resolve-Path -LiteralPath $DistDir).Path
$spec = Get-Content -LiteralPath $BuildSpecPath -Raw | ConvertFrom-Json
$version = [string]$spec.version
Assert (-not [string]::IsNullOrWhiteSpace($version)) "version missing from $BuildSpecPath"

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    # Do not call this "release": on Windows it would collide with the
    # multi-config "Release" build output directory.
    $OutputDir = Join-Path (Split-Path -Parent $dist) "release-artifacts"
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDir).Path

$setupSource = Join-Path $dist "PersianLiveCaption-Setup.exe"
Assert (Test-Path -LiteralPath $setupSource -PathType Leaf) "missing $setupSource"

$required = @(
    "obs-plugins\64bit\PersianLiveCaption.dll",
    "data\obs-plugins\PersianLiveCaption\manifest.json",
    "data\obs-plugins\PersianLiveCaption\LICENSE",
    "data\obs-plugins\PersianLiveCaption\THIRD_PARTY_NOTICES.txt",
    "data\obs-plugins\PersianLiveCaption\locale\en-US.ini",
    "data\obs-plugins\PersianLiveCaption\locale\fa-IR.ini",
    "data\obs-plugins\PersianLiveCaption\locale\fa.ini",
    "data\obs-plugins\PersianLiveCaption\models\en-fa.tzf",
    "data\obs-plugins\PersianLiveCaption\models\silero_vad.onnx"
)
foreach ($relative in $required) {
    Assert (Test-Path -LiteralPath (Join-Path $dist $relative) -PathType Leaf) `
        "missing portable file $relative"
}

$legacyEntries = New-Object System.Collections.Generic.List[object]
$obs33Entries = New-Object System.Collections.Generic.List[object]
$distPrefix = $dist.TrimEnd("\") + "\"
$files = Get-ChildItem -LiteralPath $dist -Recurse -File | Sort-Object FullName
foreach ($file in $files) {
    $relative = $file.FullName.Substring($distPrefix.Length)
    if ($relative -ieq "PersianLiveCaption-Setup.exe") { continue }

    $legacyName = $relative -replace "\\", "/"
    if ($relative -match "^obs-plugins\\64bit\\(.+)$") {
        $suffix = $Matches[1] -replace "\\", "/"
        $obs33Name = "plugins/PersianLiveCaption/$suffix"
    } elseif ($relative -match "^data\\obs-plugins\\PersianLiveCaption\\(.+)$") {
        $suffix = $Matches[1] -replace "\\", "/"
        $obs33Name = "plugins/PersianLiveCaption/data/$suffix"
    } else {
        throw "Unexpected staged file outside the OBS plugin layout: $relative"
    }
    $legacyEntries.Add([pscustomobject]@{ Source = $relative; Entry = $legacyName })
    $obs33Entries.Add([pscustomobject]@{ Source = $relative; Entry = $obs33Name })
}

$legacyZip = Join-Path $output "PersianLiveCaption-$version-windows-x64.zip"
$obs33Zip = Join-Path $output "PersianLiveCaption-$version-windows-x64-obs33.zip"
$setupTarget = Join-Path $output "PersianLiveCaption-Setup.exe"

New-PortableZip -ZipPath $legacyZip -SourceRoot $dist -Entries $legacyEntries.ToArray()
New-PortableZip -ZipPath $obs33Zip -SourceRoot $dist -Entries $obs33Entries.ToArray()
Copy-Item -LiteralPath $setupSource -Destination $setupTarget -Force

Write-Host "Portable ZIP (OBS 32 layout): $legacyZip"
Write-Host "Portable ZIP (OBS 33+ layout): $obs33Zip"
Write-Host "Installer: $setupTarget"
