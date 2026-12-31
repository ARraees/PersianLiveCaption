[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string[]]$Files,
    [string]$TimestampUrl = "http://timestamp.digicert.com"
)

$ErrorActionPreference = "Stop"

# Credentials are supplied through environment variables so they never appear
# in workflow command lines. Expected variables:
#   WINDOWS_CERTIFICATE_BASE64  - base64-encoded PFX code signing certificate
#   WINDOWS_CERTIFICATE_PASSWORD - PFX password (may be empty)
$certificateBase64 = $env:WINDOWS_CERTIFICATE_BASE64
$certificatePassword = $env:WINDOWS_CERTIFICATE_PASSWORD
if ([string]::IsNullOrWhiteSpace($certificateBase64)) {
    throw "WINDOWS_CERTIFICATE_BASE64 is not set."
}
if ($null -eq $certificatePassword) { $certificatePassword = "" }

foreach ($file in $Files) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "File to sign not found: $file"
    }
}

function Find-SignTool {
    $command = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $kitsRoot = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\bin"
    if (Test-Path -LiteralPath $kitsRoot) {
        $candidate = Get-ChildItem -LiteralPath $kitsRoot -Recurse -Filter signtool.exe `
            -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match "\\x64\\signtool\.exe$" } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($candidate) { return $candidate.FullName }
    }
    throw "signtool.exe was not found. Install the Windows SDK code signing tools."
}

$signTool = Find-SignTool
$tempPfx = Join-Path ([System.IO.Path]::GetTempPath()) `
    ("plc-sign-" + [Guid]::NewGuid().ToString("N") + ".pfx")
$certificate = $null
$store = $null

try {
    [System.IO.File]::WriteAllBytes(
        $tempPfx, [Convert]::FromBase64String($certificateBase64))

    $flags = [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::UserKeySet -bor `
        [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::PersistKeySet
    $certificate = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2(
        $tempPfx, $certificatePassword, $flags)

    $store = New-Object System.Security.Cryptography.X509Certificates.X509Store(
        "My", "CurrentUser")
    $store.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite)
    $store.Add($certificate)
    $store.Close()
    $store = $null

    foreach ($file in $Files) {
        $fullPath = (Resolve-Path -LiteralPath $file).Path
        & $signTool sign /sha1 $certificate.Thumbprint /fd SHA256 `
            /tr $TimestampUrl /td SHA256 $fullPath
        if ($LASTEXITCODE -ne 0) {
            throw "signtool failed for $fullPath (exit code $LASTEXITCODE)"
        }

        $signature = Get-AuthenticodeSignature -LiteralPath $fullPath
        if ($signature.Status -eq "NotSigned" -or -not $signature.SignerCertificate) {
            throw "Authenticode signature verification failed for $fullPath"
        }
        if ($signature.Status -ne "Valid") {
            Write-Warning "Signature for $fullPath has status $($signature.Status)."
        }
        Write-Host "Signed $fullPath ($($signature.Status), $($signature.SignerCertificate.Subject))"
    }
} finally {
    if ($store) {
        try { $store.Close() } catch { }
    }
    if ($certificate) {
        try {
            $removeStore = New-Object System.Security.Cryptography.X509Certificates.X509Store(
                "My", "CurrentUser")
            $removeStore.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite)
            $removeStore.Remove($certificate)
            $removeStore.Close()
        } catch {
            Write-Warning "Could not remove the temporary certificate: $($_.Exception.Message)"
        }
        $certificate.Dispose()
    }
    Remove-Item -LiteralPath $tempPfx -Force -ErrorAction SilentlyContinue
}
