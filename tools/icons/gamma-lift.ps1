# QUEUE-19 icons: lift the mid-tones of a workbench render (the AW crossbow's albedo is almost
# black; the MWR CAC icons are lit much brighter). GDI+ gamma on RGB, alpha untouched.
param(
    [Parameter(Mandatory = $true)][string]$Source,
    [Parameter(Mandatory = $true)][string]$Out,
    [double]$Gamma = 2.2
)
Add-Type -AssemblyName System.Drawing
$img = [System.Drawing.Image]::FromFile($Source)
$bmp = New-Object System.Drawing.Bitmap ([int]$img.Width), ([int]$img.Height), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::Transparent)
$attrs = New-Object System.Drawing.Imaging.ImageAttributes
$attrs.SetGamma([float]$Gamma)
$rect = New-Object System.Drawing.Rectangle 0, 0, ([int]$img.Width), ([int]$img.Height)
$g.DrawImage($img, $rect, 0, 0, ([int]$img.Width), ([int]$img.Height), [System.Drawing.GraphicsUnit]::Pixel, $attrs)
$g.Dispose()
$attrs.Dispose()
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
$img.Dispose()
"wrote $Out (gamma $Gamma)"
