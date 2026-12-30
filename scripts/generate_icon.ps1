param(
    [string]$Output = "$PSScriptRoot\..\assets\app.ico"
)

# Generates the PersianLiveCaption application icon (multi-size ICO with PNG
# frames) without external dependencies. Run manually when the icon design
# changes; the generated assets/app.ico is committed to the repository.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function New-IconFrame([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)

    $r = [Math]::Max(2.0, $size * 0.22)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $rect = New-Object System.Drawing.RectangleF(0, 0, $size, $size)
    $d = $r * 2
    $path.AddArc(0, 0, $d, $d, 180, 90)
    $path.AddArc($size - $d, 0, $d, $d, 270, 90)
    $path.AddArc($size - $d, $size - $d, $d, $d, 0, 90)
    $path.AddArc(0, $size - $d, $d, $d, 90, 90)
    $path.CloseFigure()

    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        $rect,
        [System.Drawing.Color]::FromArgb(255, 15, 23, 42),
        [System.Drawing.Color]::FromArgb(255, 30, 64, 175),
        45.0)
    $g.FillPath($brush, $path)
    $brush.Dispose()
    $path.Dispose()

    # Subtitle bars: two full-width light bars and one accent bar.
    $pad = $size * 0.2
    $barH = [Math]::Max(1.0, $size * 0.105)
    $barR = $barH / 2.0
    $bars = @(
        @(0.22, 0.34, 0.56, $false),
        @(0.22, 0.52, 0.42, $false),
        @(0.46, 0.70, 0.36, $true)
    )
    foreach ($bar in $bars) {
        $x = $size * $bar[1]
        $y = $size * $bar[0]
        $w = $size * $bar[2]
        $isAccent = $bar[3]
        $color = if ($isAccent) {
            [System.Drawing.Color]::FromArgb(255, 251, 146, 60)
        } else {
            [System.Drawing.Color]::FromArgb(255, 248, 250, 252)
        }
        $barPath = New-Object System.Drawing.Drawing2D.GraphicsPath
        $bd = $barR * 2
        $barPath.AddArc($x, $y, $bd, $barH, 90, 180)
        $barPath.AddArc($x + $w - $bd, $y, $bd, $barH, 270, 180)
        $barPath.CloseFigure()
        $barBrush = New-Object System.Drawing.SolidBrush($color)
        $g.FillPath($barBrush, $barPath)
        $barBrush.Dispose()
        $barPath.Dispose()
    }

    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    return $ms.ToArray()
}

$sizes = @(256, 128, 64, 48, 32, 16)
$frames = @()
foreach ($s in $sizes) { $frames += ,@($s, (New-IconFrame $s)) }

$dir = Split-Path -Parent $Output
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }

$out = New-Object System.IO.MemoryStream
$writer = New-Object System.IO.BinaryWriter($out)
$writer.Write([UInt16]0)
$writer.Write([UInt16]1)
$writer.Write([UInt16]$frames.Count)
$offset = 6 + 16 * $frames.Count
foreach ($frame in $frames) {
    $s = [int]$frame[0]
    $data = [byte[]]$frame[1]
    $dim = if ($s -ge 256) { 0 } else { $s }
    $writer.Write([byte]$dim)
    $writer.Write([byte]$dim)
    $writer.Write([byte]0)
    $writer.Write([byte]0)
    $writer.Write([UInt16]1)
    $writer.Write([UInt16]32)
    $writer.Write([UInt32]$data.Length)
    $writer.Write([UInt32]$offset)
    $offset += $data.Length
}
foreach ($frame in $frames) {
    $writer.Write([byte[]]$frame[1])
}
$writer.Flush()
[System.IO.File]::WriteAllBytes($Output, $out.ToArray())
$writer.Dispose()
$out.Dispose()
Write-Host "Wrote $Output"
