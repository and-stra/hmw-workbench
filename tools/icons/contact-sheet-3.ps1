# QUEUE-19 icon mode: contact sheet 3 - the stock MWR CAC icon images next to our studio renders,
# all on the same flat background at the same cell size.
param(
    [string]$Dir = "F:\hmw-workbench\review\icons",
    [string]$Crossbow = "F:\games\Call of Duty Modern Warfare Remastered\dump\hmw_aw_weapons\images\wpn_iw5_exocrossbow_icon_cac.png",
    [string]$L118A = "F:\hmw-workbench\review\icons\l118a\npc_l118a_iw5_icon_cac_trim.png",
    [string]$Out = "F:\hmw-workbench\review\icons\contact-sheet-3.png"
)
Add-Type -AssemblyName System.Drawing
$cellW = 512
$cellH = 280
$sheet = New-Object System.Drawing.Bitmap ($cellW * 3), ($cellH * 2)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::FromArgb(255, 20, 22, 26))
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object System.Drawing.Font "Consolas", 12

function Cell([string]$label, [string]$path, [int]$col, [int]$row) {
    $x = $col * $cellW
    $y = $row * $cellH
    if (Test-Path $path) {
        $img = [System.Drawing.Image]::FromFile($path)
        $boxW = $cellW - 12
        $boxH = $cellH - 32
        $scale = [math]::Min($boxW / $img.Width, $boxH / $img.Height)
        $drawW = [int]($img.Width * $scale)
        $drawH = [int]($img.Height * $scale)
        $g.DrawImage($img, (New-Object System.Drawing.Rectangle ($x + [int](($cellW - $drawW) / 2)), ($y + 26 + [int](($boxH - $drawH) / 2)), $drawW, $drawH))
        $img.Dispose()
    }
    $g.DrawString($label, $font, [System.Drawing.Brushes]::White, [float]($x + 8), [float]($y + 4))
}

$stock = Join-Path $Dir "stock"
Cell "stock: Dragunov (sni_dragunov)" (Join-Path $stock "sni_dragunov.png") 0 0
Cell "ours: crossbow (icon mode)" $Crossbow 1 0
Cell "stock: R700 (sni_r700)" (Join-Path $stock "sni_r700.png") 2 0
Cell "stock: AK-47 (asl_ak47)" (Join-Path $stock "asl_ak47.png") 0 1
Cell "stock: MP5 (smg_mp5)" (Join-Path $stock "smg_mp5.png") 1 1
Cell "ours: L118A (icon mode)" $L118A 2 1

$g.Dispose()
$sheet.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$sheet.Dispose()
"wrote $Out"