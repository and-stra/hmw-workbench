# QUEUE-19 icon mode: contact sheet 2 - our studio icons next to the stock MWR CAC row icons.
# Row 1: our render of the same gun (L118A) + the crossbow; row 2: the in-game stock rows.
param(
    [string]$Crossbow = "F:\games\Call of Duty Modern Warfare Remastered\dump\hmw_aw_weapons\images\wpn_iw5_exocrossbow_icon_cac.png",
    [string]$L118A = "F:\hmw-workbench\review\icons\l118a\npc_l118a_iw5_icon_cac.png",
    [string]$Screenshot = "F:\hmw-workspace\reports\q19-shots\crossbow-preview-fix4.png",
    [string]$Out = "F:\hmw-workbench\review\icons\contact-sheet-2.png"
)
Add-Type -AssemblyName System.Drawing
$cellW = 512
$cellH = 300
$sheet = New-Object System.Drawing.Bitmap ($cellW * 2), ($cellH * 2)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::FromArgb(255, 28, 30, 34))
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object System.Drawing.Font "Consolas", 12

function Cell([string]$label, [System.Drawing.Image]$image, [int]$col, [int]$row, $srcRect) {
    $x = $col * $cellW
    $y = $row * $cellH
    if ($image -ne $null) {
        if ($srcRect -ne $null) {
            $g.DrawImage($image, (New-Object System.Drawing.Rectangle ($x + 6), ($y + 26), ($cellW - 12), ($cellH - 32)), $srcRect, [System.Drawing.GraphicsUnit]::Pixel)
        } else {
            $g.DrawImage($image, (New-Object System.Drawing.Rectangle ($x + 6), ($y + 26), ($cellW - 12), ($cellH - 32)))
        }
    }
    $g.DrawString($label, $font, [System.Drawing.Brushes]::White, [float]($x + 8), [float]($y + 4))
}

$cb = [System.Drawing.Image]::FromFile($Crossbow)
$l1 = [System.Drawing.Image]::FromFile($L118A)
$shot = [System.Drawing.Image]::FromFile($Screenshot)

Cell "crossbow - new icon mode (512x256)" $cb 0 0 $null
Cell "L118A - new icon mode (512x256)" $l1 1 0 $null
Cell "R700 row - stock icon (in-game)" $shot 0 1 (New-Object System.Drawing.Rectangle 384, 388, 170, 52)
Cell "Dragunov row - stock icon (in-game)" $shot 1 1 (New-Object System.Drawing.Rectangle 384, 303, 170, 52)

$g.Dispose()
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$sheet.Dispose()
$cb.Dispose(); $l1.Dispose(); $shot.Dispose()
"wrote $Out"