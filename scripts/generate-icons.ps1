# Generates resources/kestrel.ico and resources/kestrel.png.
# Requires Windows PowerShell with System.Drawing (runs on Windows only).
# Usage: pwsh -File scripts/generate-icons.ps1

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$resourcesDir = Resolve-Path (Join-Path $scriptDir "..\resources")

function New-IconPng([int]$size) {
  $bmp = New-Object System.Drawing.Bitmap $size, $size
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
  $g.Clear([System.Drawing.Color]::Transparent)

  $margin = [float]($size * 0.06)
  $radius = [float]($size * 0.22)
  $w = [float]($size - 2 * $margin)
  $h = [float]($size - 2 * $margin)
  $d = [float]($radius * 2)

  $path = New-Object System.Drawing.Drawing2D.GraphicsPath
  $path.AddArc($margin, $margin, $d, $d, 180, 90)
  $path.AddArc($margin + $w - $d, $margin, $d, $d, 270, 90)
  $path.AddArc($margin + $w - $d, $margin + $h - $d, $d, $d, 0, 90)
  $path.AddArc($margin, $margin + $h - $d, $d, $d, 90, 90)
  $path.CloseFigure()

  $rect = New-Object System.Drawing.RectangleF($margin, $margin, $w, $h)
  $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
    $rect,
    [System.Drawing.Color]::FromArgb(66, 133, 244),
    [System.Drawing.Color]::FromArgb(26, 115, 232),
    45.0)
  $g.FillPath($brush, $path)

  $fontSize = [float]($size * 0.56)
  $font = New-Object System.Drawing.Font(
    "Segoe UI", $fontSize, [System.Drawing.FontStyle]::Bold,
    [System.Drawing.GraphicsUnit]::Pixel)
  $sf = New-Object System.Drawing.StringFormat
  $sf.Alignment = [System.Drawing.StringAlignment]::Center
  $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
  $textRect = New-Object System.Drawing.RectangleF(0, [float](-$size * 0.03), $size, $size)
  $g.DrawString("K", $font, [System.Drawing.Brushes]::White, $textRect, $sf)

  $ms = New-Object System.IO.MemoryStream
  $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
  $bytes = $ms.ToArray()
  $ms.Dispose()
  $font.Dispose()
  $brush.Dispose()
  $path.Dispose()
  $g.Dispose()
  $bmp.Dispose()
  return $bytes
}

# PNG for Linux / desktop environments.
$pngBytes = New-IconPng 256
$pngPath = Join-Path $resourcesDir "kestrel.png"
[System.IO.File]::WriteAllBytes($pngPath, $pngBytes)
Write-Host "Wrote $pngPath"

# Multi-resolution ICO (PNG-compressed entries, supported on Windows Vista+).
$sizes = @(16, 24, 32, 48, 64, 128, 256)
$images = @()
foreach ($s in $sizes) {
  $images += [pscustomobject]@{ Size = $s; Data = [byte[]](New-IconPng $s) }
}

$icoPath = Join-Path $resourcesDir "kestrel.ico"
$fs = [System.IO.File]::Create($icoPath)
$bw = New-Object System.IO.BinaryWriter($fs)

$bw.Write([uint16]0)               # reserved
$bw.Write([uint16]1)               # type: icon
$bw.Write([uint16]$sizes.Count)    # image count

$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $images.Count; $i++) {
  $size = $images[$i].Size
  $data = $images[$i].Data
  $bw.Write([byte]($(if ($size -ge 256) { 0 } else { $size })))
  $bw.Write([byte]($(if ($size -ge 256) { 0 } else { $size })))
  $bw.Write([byte]0)               # color count
  $bw.Write([byte]0)               # reserved
  $bw.Write([uint16]1)             # planes
  $bw.Write([uint16]32)            # bit count
  $bw.Write([uint32]$data.Length)  # bytes in resource
  $bw.Write([uint32]$offset)       # image offset
  $offset += $data.Length
}
for ($i = 0; $i -lt $images.Count; $i++) {
  $data = $images[$i].Data
  $bw.Write($data, 0, $data.Length)
}
$bw.Flush()
$bw.Dispose()
$fs.Dispose()
Write-Host "Wrote $icoPath"
