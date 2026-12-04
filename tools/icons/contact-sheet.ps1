# QUEUE-19 icons: 2x2 contact sheet (crossbow render vs the stock MWR sniper look).
param(
    [string]$Crossbow = "F:\hmw-workbench\review\icons\cb-b-g.png",
    [string]$Reference = "F:\hmw-workbench\review\icons\l118a-model.png",
    [string]$Screenshot = "F:\hmw-workspace\reports\q19-shots\crossbow-preview-fix4.png",
    [string]$Out = "F:\hmw-workbench\review\icons\contact-sheet.png"
)
Add-Type -AssemblyName System.Drawing
$cellW = 512
$cellH = 290
$sheet = New-Object System.Drawing.Bitmap ($cellW * 2), ($cellH * 2)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::FromArgb(255, 26, 28, 32))
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object System.Drawing.Font "Consolas", 12

function Cell([string]$label, [System.Drawing.Image]$image, [int]$col, [int]$row, $srcRect) {
    $x = $col * $cellW
    $y = $row * $cellH
    if ($image -ne $null) {
        if ($srcRect -ne $null) {
            $g.DrawImage($image, (New-Object System.Drawing.Rectangle ($x + 4), ($y + 24), ($cellW - 8), ($cellH - 28)), $srcRect, [System.Drawing.GraphicsUnit]::Pixel)
        } else {
            $g.DrawImage($image, (New-Object System.Drawing.Rectangle ($x + 4), ($y + 24), ($cellW - 8), ($cellH - 28)))
        }
    }
    $g.DrawString($label, $font, [System.Drawing.Brushes]::White, [float]($x + 6), [float]($y + 2))
}

$cb = [System.Drawing.Image]::FromFile($Crossbow)
$ref = [System.Drawing.Image]::FromFile($Reference)
$shot = [System.Drawing.Image]::FromFile($Screenshot)

Cell "crossbow render (new icon)" $cb 0 0 $null
Cell "L118A render (same pipeline)" $ref 1 0 $null
Cell "R700 icon (in-game)" $shot 0 1 (New-Object System.Drawing.Rectangle 384, 388, 170, 52)
Cell "Dragunov icon (in-game)" $shot 1 1 (New-Object System.Drawing.Rectangle 384, 303, 170, 52)

$g.Dispose()
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$sheet.Dispose()
$cb.Dispose(); $ref.Dispose(); $shot.Dispose()
"wrote $Out"

