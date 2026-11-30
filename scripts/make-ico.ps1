# アプリのアイコン（.ico）を作る。CMake がビルドのたびに起こす（Windows PowerShell 5.1 と System.Drawing だけ）。
#   元の絵は nem.mac の Resources/AppIcon.png（nem.mac の scripts/make-icon.swift の出力。角丸・影・透過つき 1024px）。
#   絵はそのまま縮めるだけ。W-9 の考え方で、.ico はリポジトリに置かない。
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Output
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$sizes = @(16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
$source32 = [System.Drawing.Image]::FromFile((Resolve-Path -LiteralPath $Source).ProviderPath)
$images = @()
try {
    foreach ($size in $sizes) {
        $bitmap = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $attributes = New-Object System.Drawing.Imaging.ImageAttributes
        $stream = New-Object System.IO.MemoryStream
        try {
            $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
            $graphics.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
            # 端の画素が外の色と混ざらないようにする
            $attributes.SetWrapMode([System.Drawing.Drawing2D.WrapMode]::TileFlipXY)
            $target = New-Object System.Drawing.Rectangle(0, 0, $size, $size)
            $graphics.DrawImage($source32, $target, 0, 0, $source32.Width, $source32.Height,
                [System.Drawing.GraphicsUnit]::Pixel, $attributes)
            $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
            $images += , $stream.ToArray()
        } finally {
            $stream.Dispose()
            $attributes.Dispose()
            $graphics.Dispose()
            $bitmap.Dispose()
        }
    }
} finally {
    $source32.Dispose()
}

# ICO: ICONDIR（6 バイト）+ ICONDIRENTRY（16 バイト x 枚数）+ 各画像（PNG のまま）
$file = New-Object System.IO.MemoryStream
$writer = New-Object System.IO.BinaryWriter($file)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $side = [byte]($sizes[$i] % 256)   # 256 は 0 と書く
    $writer.Write($side)
    $writer.Write($side)
    $writer.Write([byte]0)
    $writer.Write([byte]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([uint32]$images[$i].Length)
    $writer.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($image in $images) { $writer.Write([byte[]]$image) }
$writer.Flush()
$directory = Split-Path -Parent $Output
if ($directory) { New-Item -ItemType Directory -Force -Path $directory | Out-Null }
[System.IO.File]::WriteAllBytes($Output, $file.ToArray())
$writer.Dispose()
Write-Host "[make-ico] $Output ($($sizes.Count) sizes)"
