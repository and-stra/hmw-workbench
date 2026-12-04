# QUEUE-19 icon mode: contact sheet 5 - top-lit sheet 4 layout + 2x crop pairs of the stock area,
# so the edge lighting is visible on a phone.
param(
    [string]$Dir = "F:\hmw-workbench\review\icons",
    [string]$Crossbow = "F:\games\Call of Duty Modern Warfare Remastered\dump\hmw_aw_weapons\images\wpn_iw5_exocrossbow_icon_cac.png",
    [string]$L118A = "F:\hmw-workbench\review\icons\l118a\npc_l118a_iw5_icon_cac_trim.png",
    [string]$Out = "F:\hmw-workbench\review\icons\contact-sheet-5.png"
)
Add-Type -AssemblyName System.Drawing
$cellW = 512
$cellH = 280
$sheet = New-Object System.Drawing.Bitmap ($cellW * 3), ($cellH * 3)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::FromArgb(255, 20, 22, 26))
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object System.Drawing.Font "Consolas", 12

function Cell([string]$label, [string]$path, [int]$col, [int]$row, $srcRect) {
    $x = $col * $cellW
    $y = $row * $cellH
    if (Test-Path $path) {
        $img = [System.Drawing.Image]::FromFile($path)
        if ($srcRect -ne $null) {
            $g.DrawImage($img, (New-Object System.Drawing.Rectangle ($x + 6), ($y + 26), ($cellW - 12), ($cellH - 32)), $srcRect, [System.Drawing.GraphicsUnit]::Pixel)
        } else {
            $boxW = $cellW - 12; $boxH = $cellH - 32
            $scale = [math]::Min($boxW / $img.Width, $boxH / $img.Height)
            $drawW = [int]($img.Width * $scale); $drawH = [int]($img.Height * $scale)
            $g.DrawImage($img, (New-Object System.Drawing.Rectangle ($x + [int](($cellW - $drawW) / 2)), ($y + 26 + [int](($boxH - $drawH) / 2)), $drawW, $drawH))
        }
        $img.Dispose()
    }
    $g.DrawString($label, $font, [System.Drawing.Brushes]::White, [float]($x + 8), [float]($y + 4))
}

$stock = Join-Path $Dir "stock"
Cell "stock: Dragunov (sni_dragunov)" (Join-Path $stock "sni_dragunov.png") 0 0
Cell "ours: crossbow (icon mode, top-lit)" $Crossbow 1 0
Cell "stock: R700 (sni_r700)" (Join-Path $stock "sni_r700.png") 2 0
Cell "stock: AK-47 (asl_ak47)" (Join-Path $stock "asl_ak47.png") 0 1
Cell "stock: MP5 (smg_mp5)" (Join-Path $stock "smg_mp5.png") 1 1
Cell "ours: L118A (icon mode)" $L118A 2 1
# 2x crops of the stock area: the upper edge must be the bright side
Cell "2x crop: our crossbow stock" $Crossbow 0 2 (New-Object System.Drawing.Rectangle 300, 70, 190, 130)
Cell "2x crop: stock R700 stock" (Join-Path $stock "sni_r700.png") 1 2 (New-Object System.Drawing.Rectangle 330, 80, 180, 120)
Cell "upper edge = lit side" $Crossbow 2 2 (New-Object System.Drawing.Rectangle 330, 40, 170, 90)

$g.Dispose()
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$sheet.Dispose()
"wrote $Out"