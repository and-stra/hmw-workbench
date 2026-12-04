# QUEUE-19 icons: crop a render to its alpha bounding box and centre it in a fixed canvas.
# The workbench orbits the model origin (tag_weapon), so the gun sits off-centre in the frame;
# the CAC icons are centred with a small margin.
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$OutPath,
    [int]$Width = 512,
    [int]$Height = 256,
    [double]$Margin = 0.04
)
Add-Type -AssemblyName System.Drawing
$img = New-Object System.Drawing.Bitmap $Source

$minX = $img.Width; $minY = $img.Height; $maxX = -1; $maxY = -1
for ($y = 0; $y -lt $img.Height; $y++) {
    for ($x = 0; $x -lt $img.Width; $x++) {
        if ($img.GetPixel($x, $y).A -gt 8) {
            if ($x -lt $minX) { $minX = $x }
            if ($x -gt $maxX) { $maxX = $x }
            if ($y -lt $minY) { $minY = $y }
            if ($y -gt $maxY) { $maxY = $y }
        }
    }
}
if ($maxX -lt 0) { throw "no opaque pixels in $Source" }

$contentW = $maxX - $minX + 1
$contentH = $maxY - $minY + 1
$padX = [int]($Width * $Margin)
$padY = [int]($Height * $Margin)
$scale = [math]::Min(($Width - 2 * $padX) / $contentW, ($Height - 2 * $padY) / $contentH)
$drawW = [int]($contentW * $scale)
$drawH = [int]($contentH * $scale)
$dstX = [int](($Width - $drawW) / 2)
$dstY = [int](($Height - $drawH) / 2)

$canvas = New-Object System.Drawing.Bitmap ([int]$Width), ([int]$Height)
$g = [System.Drawing.Graphics]::FromImage($canvas)
$g.Clear([System.Drawing.Color]::Transparent)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$g.DrawImage($img,
    (New-Object System.Drawing.Rectangle $dstX, $dstY, $drawW, $drawH),
    (New-Object System.Drawing.Rectangle $minX, $minY, $contentW, $contentH),
    [System.Drawing.GraphicsUnit]::Pixel)
$g.Dispose()
$canvas.Save($OutPath, [System.Drawing.Imaging.ImageFormat]::Png)
$canvas.Dispose()
$img.Dispose()
"wrote $OutPath (content ${contentW}x${contentH} -> ${drawW}x${drawH})"
