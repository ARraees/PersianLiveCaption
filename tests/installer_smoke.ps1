[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$SetupPath,
    [Parameter(Mandatory = $true)][string]$DistDir,
    [Parameter(Mandatory = $true)][string]$ObsDir,
    [Parameter(Mandatory = $true)][string]$ObsExeSource
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Assert([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw "ASSERT FAILED: $Message" }
}

function Get-Sha256([string]$Path) {
    (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
}

$setup = (Resolve-Path -LiteralPath $SetupPath).Path
$dist = (Resolve-Path -LiteralPath $DistDir).Path
$obsExeSource = (Resolve-Path -LiteralPath $ObsExeSource).Path
$obs = [System.IO.Path]::GetFullPath($ObsDir)
if (-not (Test-Path -LiteralPath $obsExeSource -PathType Leaf)) {
    throw "OBS executable not found: $obsExeSource"
}

$uninstaller = Join-Path $obs "UNINSTALL_PersianLiveCaption.exe"
# The installer writes HKLM when elevated and HKCU otherwise.
$registryKeys = @(
    "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption",
    "HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption"
)
$registryKey = $null
$stubDir = Join-Path ([System.IO.Path]::GetTempPath()) ("plc-obs-stub-" + [Guid]::NewGuid().ToString("N"))
$stubProcess = $null

function Find-UninstallRegistryKey {
    foreach ($candidate in $registryKeys) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    return $null
}

function Remove-UninstallRegistryKeys {
    foreach ($candidate in $registryKeys) {
        Remove-Item -LiteralPath $candidate -Recurse -Force -ErrorAction SilentlyContinue
    }
}

try {
    # Start from a clean OBS-like directory.
    if (Test-Path -LiteralPath $obs) {
        Remove-Item -LiteralPath $obs -Recurse -Force
    }
    Remove-UninstallRegistryKeys
    New-Item -ItemType Directory -Force -Path (Join-Path $obs "bin\64bit") | Out-Null
    Copy-Item -LiteralPath $obsExeSource -Destination (Join-Path $obs "bin\64bit\obs64.exe")

    $userFileRoot = Join-Path $obs "user_subtitles.txt"
    $userFileData = Join-Path $obs "data\obs-plugins\PersianLiveCaption\user_subtitles.txt"
    Set-Content -LiteralPath $userFileRoot -Value "User subtitle file" -Encoding UTF8
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $userFileData) | Out-Null
    Set-Content -LiteralPath $userFileData -Value "User subtitle data" -Encoding UTF8

    Write-Host "=== Silent install ==="
    $proc = Start-Process -FilePath $setup `
        -ArgumentList "--silent --install --obs `"$obs`"" -Wait -PassThru
    Assert ($proc.ExitCode -eq 0) "silent install exit code $($proc.ExitCode)"

    $expected = @{
        "obs-plugins\64bit\PersianLiveCaption.dll" = "obs-plugins\64bit\PersianLiveCaption.dll"
        "data\obs-plugins\PersianLiveCaption\locale\en-US.ini" = "data\obs-plugins\PersianLiveCaption\locale\en-US.ini"
        "data\obs-plugins\PersianLiveCaption\locale\fa-IR.ini" = "data\obs-plugins\PersianLiveCaption\locale\fa-IR.ini"
        "data\obs-plugins\PersianLiveCaption\locale\fa.ini" = "data\obs-plugins\PersianLiveCaption\locale\fa.ini"
        "data\obs-plugins\PersianLiveCaption\manifest.json" = "data\obs-plugins\PersianLiveCaption\manifest.json"
        "data\obs-plugins\PersianLiveCaption\LICENSE" = "data\obs-plugins\PersianLiveCaption\LICENSE"
        "data\obs-plugins\PersianLiveCaption\THIRD_PARTY_NOTICES.txt" = "data\obs-plugins\PersianLiveCaption\THIRD_PARTY_NOTICES.txt"
        "data\obs-plugins\PersianLiveCaption\models\en-fa.tzf" = "data\obs-plugins\PersianLiveCaption\models\en-fa.tzf"
        "data\obs-plugins\PersianLiveCaption\models\silero_vad.onnx" = "data\obs-plugins\PersianLiveCaption\models\silero_vad.onnx"
    }
    foreach ($relative in $expected.Keys) {
        $installed = Join-Path $obs $relative
        $source = Join-Path $dist $expected[$relative]
        Assert (Test-Path -LiteralPath $installed -PathType Leaf) "missing installed $relative"
        Assert (Test-Path -LiteralPath $source -PathType Leaf) "missing staged $relative"
        Assert ((Get-Sha256 $installed) -eq (Get-Sha256 $source)) "hash mismatch $relative"
    }

    $setupVersion = (Get-Item -LiteralPath $setup).VersionInfo.FileVersion
    Assert (-not [string]::IsNullOrWhiteSpace($setupVersion)) "missing setup version"
    Assert (Test-Path -LiteralPath $uninstaller -PathType Leaf) "uninstaller missing"
    Assert ((Get-Item -LiteralPath $uninstaller).VersionInfo.FileVersion -eq $setupVersion) "uninstaller version"
    Assert ((Get-Item -LiteralPath $setup).VersionInfo.FileVersion -eq $setupVersion) "setup version"

    $registryKey = Find-UninstallRegistryKey
    Assert (-not [string]::IsNullOrEmpty($registryKey)) "uninstall registry key missing"
    $reg = Get-ItemProperty -LiteralPath $registryKey
    Assert ($reg.DisplayName -eq "Persian Live Caption for OBS") "DisplayName"
    Assert ($reg.DisplayVersion -eq $setupVersion) "DisplayVersion"
    Assert ($reg.Publisher -eq "PersianLiveCaption") "Publisher"
    Assert ($reg.InstallLocation -eq $obs) "InstallLocation"
    Assert ($reg.DisplayIcon -eq "`"$uninstaller`",0") "DisplayIcon"
    Assert ($reg.UninstallString -eq "`"$uninstaller`"") "UninstallString"
    Assert ($reg.QuietUninstallString -eq "`"$uninstaller`" --silent --yes") "QuietUninstallString"
    Assert ($reg.InstallDate -match "^\d{8}$") "InstallDate"
    Assert ($reg.URLInfoAbout -eq "https://github.com/ARraees/obs-PersianLiveCaption") "URLInfoAbout"
    Assert ($reg.URLUpdateInfo -eq "https://github.com/ARraees/obs-PersianLiveCaption") "URLUpdateInfo"
    Assert ($reg.HelpLink -eq "https://github.com/ARraees/obs-PersianLiveCaption") "HelpLink"
    Assert ($reg.EstimatedSize -gt 10000) "EstimatedSize $($reg.EstimatedSize)"
    Assert ($reg.NoModify -eq 1) "NoModify"
    Assert ($reg.NoRepair -eq 1) "NoRepair"
    Write-Host "Installed files, hashes, versions and registry verified."

    Write-Host "=== OBS running protection ==="
    New-Item -ItemType Directory -Force -Path $stubDir | Out-Null
    $stubExe = Join-Path $stubDir "obs64.exe"
    Copy-Item -LiteralPath (Join-Path $env:SystemRoot "System32\ping.exe") -Destination $stubExe
    $stubProcess = Start-Process -FilePath $stubExe `
        -ArgumentList @("-n", "60", "127.0.0.1") -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 500

    $beforeDll = Get-Sha256 (Join-Path $obs "obs-plugins\64bit\PersianLiveCaption.dll")
    $proc = Start-Process -FilePath $setup `
        -ArgumentList "--silent --install --obs `"$obs`"" -Wait -PassThru
    Assert ($proc.ExitCode -eq 1) "install should fail while OBS runs, got $($proc.ExitCode)"
    Assert ((Get-Sha256 (Join-Path $obs "obs-plugins\64bit\PersianLiveCaption.dll")) -eq $beforeDll) `
        "plugin DLL changed while OBS was running"

    $proc = Start-Process -FilePath $uninstaller -ArgumentList "--silent --yes" -Wait -PassThru
    Assert ($proc.ExitCode -eq 1) "uninstall should fail while OBS runs, got $($proc.ExitCode)"
    Assert (Test-Path -LiteralPath $uninstaller -PathType Leaf) "uninstaller removed while OBS was running"
    Assert (Test-Path -LiteralPath (Join-Path $obs "obs-plugins\64bit\PersianLiveCaption.dll") -PathType Leaf) `
        "plugin DLL removed while OBS was running"

    Stop-Process -Id $stubProcess.Id -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 500
    $stubProcess = $null
    Write-Host "OBS-running install and uninstall rejected without changes."

    Write-Host "=== Invalid folder ==="
    $missingDir = Join-Path ([System.IO.Path]::GetTempPath()) ("plc-no-such-obs-" + [Guid]::NewGuid().ToString("N"))
    $proc = Start-Process -FilePath $setup `
        -ArgumentList "--silent --install --obs `"$missingDir`"" -Wait -PassThru
    Assert ($proc.ExitCode -eq 1) "invalid folder should fail, got $($proc.ExitCode)"

    Write-Host "=== Silent uninstall ==="
    $proc = Start-Process -FilePath $uninstaller -ArgumentList "--silent --yes" -Wait -PassThru
    Assert ($proc.ExitCode -eq 0) "silent uninstall exit code $($proc.ExitCode)"
    Start-Sleep -Seconds 4

    Assert (-not (Test-Path -LiteralPath (Join-Path $obs "obs-plugins\64bit\PersianLiveCaption.dll"))) "plugin DLL not removed"
    Assert (-not (Test-Path -LiteralPath (Join-Path $obs "data\obs-plugins\PersianLiveCaption\locale"))) "locale directory not removed"
    Assert (-not (Test-Path -LiteralPath (Join-Path $obs "data\obs-plugins\PersianLiveCaption\models"))) "models directory not removed"
    foreach ($name in @("manifest.json", "LICENSE", "THIRD_PARTY_NOTICES.txt")) {
        Assert (-not (Test-Path -LiteralPath (Join-Path $obs "data\obs-plugins\PersianLiveCaption\$name"))) "$name not removed"
    }
    Assert (-not (Test-Path -LiteralPath $uninstaller)) "uninstaller not self-removed"
    Assert (-not (Find-UninstallRegistryKey)) "uninstall registry key not removed"
    Assert (Test-Path -LiteralPath $userFileRoot -PathType Leaf) "root user TXT removed"
    Assert (Test-Path -LiteralPath $userFileData -PathType Leaf) "plugin data user TXT removed"
    Assert ((Get-Content -LiteralPath $userFileData -Raw -Encoding UTF8) -match "User subtitle data") `
        "user TXT content changed"
    Write-Host "Silent uninstall removed the plugin and registry entry and preserved user files."
    Write-Host "ALL INSTALLER SMOKE TESTS PASSED"
} finally {
    if ($stubProcess -and -not $stubProcess.HasExited) {
        Stop-Process -Id $stubProcess.Id -Force -ErrorAction SilentlyContinue
    }
    if (Test-Path -LiteralPath $uninstaller -PathType Leaf) {
        try {
            Start-Process -FilePath $uninstaller -ArgumentList "--silent --yes" -Wait -PassThru | Out-Null
            Start-Sleep -Seconds 2
        } catch {
            Write-Warning "Cleanup uninstall failed: $($_.Exception.Message)"
        }
    }
    Remove-UninstallRegistryKeys
    Remove-Item -LiteralPath $obs -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stubDir -Recurse -Force -ErrorAction SilentlyContinue
}
