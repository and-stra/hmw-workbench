# Crop one region of a screenshot and upscale it (icon inspection without PIL).
param(
    [string]$Source,
    [string]$Out,
    [int]$X, [int]$Y, [int]$W, [int]$H,
    [int]$Scale = 3
)
Add-Type -AssemblyName System.Drawing
$img = [System.Drawing.Image]::FromFile($Source)
$bmp = [System.Drawing.Bitmap]::new($W * $Scale, $H * $Scale)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
$g.DrawImage($img, [System.Drawing.Rectangle]::new(0, 0, $bmp.Width, $bmp.Height),
    [System.Drawing.Rectangle]::new($X, $Y, $W, $H), [System.Drawing.GraphicsUnit]::Pixel)
$g.Dispose()
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
$img.Dispose()
"wrote $Out"
