param(
    [Parameter(Mandatory = $true)][string]$SourceDir,
    [Parameter(Mandatory = $true)][string]$DestDir
)

$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $DestDir | Out-Null

$models = @("en-fa.tzf", "silero_vad.onnx")
foreach ($name in $models) {
    $src = Join-Path $SourceDir ($name + ".gz")
    $dst = Join-Path $DestDir $name
    if (-not (Test-Path -LiteralPath $src)) {
        throw "Missing model archive: $src"
    }
    $needsExtract = $true
    if (Test-Path -LiteralPath $dst) {
        $srcTime = (Get-Item -LiteralPath $src).LastWriteTimeUtc
        $dstTime = (Get-Item -LiteralPath $dst).LastWriteTimeUtc
        if ($dstTime -ge $srcTime) {
            $needsExtract = $false
        }
    }
    if ($needsExtract) {
        Write-Host "Decompressing $src -> $dst"
        $in = [System.IO.File]::OpenRead($src)
        try {
            $out = [System.IO.File]::Create($dst)
            try {
                $gz = New-Object System.IO.Compression.GZipStream($in, [System.IO.Compression.CompressionMode]::Decompress)
                try {
                    $gz.CopyTo($out)
                } finally {
                    $gz.Dispose()
                }
            } finally {
                $out.Dispose()
            }
        } finally {
            $in.Dispose()
        }
    }
}
