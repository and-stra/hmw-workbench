# Workbench sheets for CLEANUP phase W (W1-W3b): drive the existing headless renderer and compose
# the grids, so every fix has before/after evidence.
#
#   powershell -File tools\sheets\make-sheets.ps1 [-Mode attach|camo|icons|maps|all] [-Weapons a,b]
#                                                 [-Limit <n>] [-Camos <n>] [-Out <dir>]
#
# Output: <Out>\attach\<weapon>.png, <Out>\camo\<weapon>.png, <Out>\icons\<weapon>_icon_cac.png,
#         <Out>\maps\<map>.png and <Out>\index.html (one page, all sheets, with the flags per cell).
# The grids are built from the same asset roots the workbench uses (workbench.json next to the exe).
param(
    [string]$Mode = "all",
    [string[]]$Weapons = @(),
    [int]$Limit = 0,
    [int]$Camos = 8,
    [string]$CamoList = '',
    [string]$Out = "F:\hmw-workspace\reports\sheets",
    [switch]$Quiet
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$exe = "F:\hmw-workbench\build\bin\Release\hmw-workbench.exe"
if (-not (Test-Path $exe)) { throw "workbench not built: $exe" }
$statstable = "F:\refs\dumps\game-newpc\assets\mp\statstable.csv"
$attachkits = "F:\refs\dumps\game-newpc\assets\mp\attachkits.csv"
$camotable = "F:\refs\binaries\h1_dump\h1_dump\mp\camotable.csv"
$mapsDir = "F:\games\Call of Duty Modern Warfare Remastered\hmw-usermaps"

if ($Weapons.Count -gt 0) {
    $Weapons = @($Weapons | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
}
if ($Weapons.Count -eq 0) {
    # the guns the 6 Dec playtest named (F1 crossbow, F4 MWR DLC, F6 attachments, F8 icons)
    $Weapons = @("h2_m4_mp", "h1_aprast_mp", "h1_aprsmg_mp", "h1_junsnp_mp", "h2_fmg9_mp",
                 "iw5_exocrossbow_mp", "h2_m320_mp", "h2_tmp_mp", "h2_as50_mp", "h1_meleefeb2_mp")
}
if ($Limit -gt 0 -and $Weapons.Count -gt $Limit) { $Weapons = $Weapons[0..($Limit - 1)] }

$cellW = 480; $cellH = 300
$labelH = 26

function Get-KitRefs {
    # the attachment refs a weapon offers: the statstable attachment columns (13..), filtered to
    # the refs attachkits.csv knows. HMW's own statstable is not dumped, so h2_/iw5_ guns that
    # have no row fall back to the full kit list of their class (a warning in the sheet).
    param([string]$Weapon)
    $rows = Import-Csv -Path $statstable -Header (1..67 | ForEach-Object { "c$_" })
    $row = $rows | Where-Object { $_.c4 -eq $Weapon -or $_.c4 -eq ($Weapon -replace '_mp$', '') } | Select-Object -First 1
    $kits = Import-Csv -Path $attachkits
    $known = @{}
    foreach ($k in $kits) { foreach ($f in @("attach1", "attach2", "attach3", "attach4")) { if ($k.$f) { $known[$k.$f] = $true } } }
    $refs = @()
    if ($row) {
        for ($i = 13; $i -le 40; $i++) {
            $v = $row."c$i"
            if ($v -and $known.ContainsKey($v)) { $refs += $v }
        }
    } else {
        # no statstable row (HMW's own table is not dumped): offer every kit the table knows,
        # the sheet flags the ones the weapon cannot mount
        $refs = @($kits | ForEach-Object { $_.attach1 } | Where-Object { $_ } | Select-Object -Unique)
    }
    return @{ refs = $refs; fromTable = [bool]$row }
}

function Get-CamoNames {
    param([int]$Count)
    if ($CamoList -and (Test-Path $CamoList)) {
        # one camo material name per line (HMW's own camo names, from the zone dumps)
        $out = @()
        foreach ($line in (Get-Content $CamoList)) {
            $name = $line.Trim()
            if (-not $name -or $name.StartsWith("#")) { continue }
            $out += [pscustomobject]@{ ref = $name; name = $name; material = $name }
            if ($out.Count -ge $Count) { break }
        }
        return $out
    }
    $rows = Import-Csv -Path $camotable -Header (1..23 | ForEach-Object { "c$_" })
    $out = @()
    foreach ($r in $rows) {
        $mat = $r.c9
        if ($mat -and $mat -ne "none" -and $mat -notmatch 'weapon_missing') { $out += [pscustomobject]@{ ref = $r.c2; name = $r.c3; material = $mat } }
        if ($out.Count -ge $Count) { break }
    }
    return $out
}

function Invoke-Workbench {
    # run the exe with stderr captured (PS 5.1 turns native stderr into a terminating error
    # under ErrorActionPreference=Stop, which is exactly the per-cell flag we want to record)
    param([string[]]$Arguments)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        return (& $exe @Arguments 2>&1 | Out-String)
    } finally {
        $ErrorActionPreference = $previous
    }
}

function Invoke-Render {
    # one cell; returns the error text ("" when the PNG was written)
    param([string[]]$Arguments, [string]$Png)
    $all = $Arguments + @("-screenshot", $Png, "-width", "$cellW", "-height", "$cellH",
                          "-view", "firstperson", "-light", "1.4")
    $err = [string](Invoke-Workbench $all) -join " "
    if (-not (Test-Path $Png)) { return ($err -replace '\s+', ' ').Trim() }
    return ""
}

function New-Grid {
    # cells: @{ file, label, flag } -> one PNG with a caption per cell
    param($Cells, [int]$Columns, [string]$Path, [string]$Title)
    $rows = [math]::Ceiling($Cells.Count / $Columns)
    $bmp = New-Object System.Drawing.Bitmap ($Columns * $cellW), ($rows * ($cellH + $labelH) + 40)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.Clear([System.Drawing.Color]::FromArgb(24, 26, 30))
    $font = New-Object System.Drawing.Font("Segoe UI", 11)
    $titleFont = New-Object System.Drawing.Font("Segoe UI", 14, [System.Drawing.FontStyle]::Bold)
    $brush = [System.Drawing.Brushes]::Gainsboro
    $bad = [System.Drawing.Brushes]::OrangeRed
    $g.DrawString($Title, $titleFont, [System.Drawing.Brushes]::White, 8, 8)
    for ($i = 0; $i -lt $Cells.Count; $i++) {
        $x = ($i % $Columns) * $cellW
        $y = [math]::Floor($i / $Columns) * ($cellH + $labelH) + 40
        if ($Cells[$i].file -and (Test-Path $Cells[$i].file)) {
            $img = [System.Drawing.Image]::FromFile($Cells[$i].file)
            $g.DrawImage($img, $x, $y, $cellW, $cellH)
            $img.Dispose()
        }
        $text = $Cells[$i].label
        if ($Cells[$i].flag) {
            $flag = $Cells[$i].flag
            if ($flag.Length -gt 70) { $flag = $flag.Substring(0, 70) + "..." }
            $text += "  [" + $flag + "]"
        }
        $g.DrawString($text, $font, $(if ($Cells[$i].flag) { $bad } else { $brush }), $x + 4, $y + $cellH + 2)
    }
    $g.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

function Add-Entry { param($List, [string]$Kind, [string]$Name, [string]$Image, [string]$Note) }

$entries = @()

if ($Mode -eq "attach" -or $Mode -eq "all") {
    foreach ($weapon in $Weapons) {
        $kit = Get-KitRefs $weapon
        $cells = @()
        $tmp = Join-Path $Out ("attach\_cells\" + $weapon)
        New-Item -ItemType Directory -Force -Path $tmp | Out-Null
        $base = Join-Path $tmp "base.png"
        $err = Invoke-Render @("-weapon", $weapon) $base
        $cells += [pscustomobject]@{ file = $base; label = "base"; flag = $err }
        foreach ($ref in $kit.refs) {
            $png = Join-Path $tmp ($ref + ".png")
            $err = Invoke-Render @("-weapon", $weapon, "-attach", $ref) $png
            $cells += [pscustomobject]@{ file = $png; label = $ref; flag = $err }
        }
        if ($cells.Count -eq 1) {
            $cells[0].flag = "no attachment row (HMW statstable not dumped)"
        }
        $png = Join-Path $Out ("attach\" + $weapon + ".png")
        New-Grid -Cells $cells -Columns 4 -Path $png -Title ("attachment sheet - " + $weapon + $(if (-not $kit.fromTable) { " (kit list not from statstable)" } else { "" }))
        $entries += [pscustomobject]@{ kind = "attach"; name = $weapon; image = $png; cells = $cells.Count; flags = @($cells | Where-Object { $_.flag }).Count }
        if (-not $Quiet) { "attach $weapon : $($cells.Count) cells, $(@($cells | Where-Object { $_.flag }).Count) flags" }
    }
}

if ($Mode -eq "camo" -or $Mode -eq "all") {
    $camosToRender = @()
    if ($CamoList -and (Test-Path $CamoList)) {
        foreach ($line in (Get-Content $CamoList)) {
            $name = $line.Trim()
            if (-not $name -or $name.StartsWith("#")) { continue }
            $camosToRender += [pscustomobject]@{ ref = $name; name = $name; material = $name }
            if ($camosToRender.Count -ge $Camos) { break }
        }
    } else {
        $camosToRender = @(Get-CamoNames $Camos)
    }
    if (-not $Quiet) { "camo list: $($camosToRender.Count) names" }
    foreach ($weapon in $Weapons) {
        $cells = @()
        $tmp = Join-Path $Out ("camo\_cells\" + $weapon)
        New-Item -ItemType Directory -Force -Path $tmp | Out-Null
        $base = Join-Path $tmp "base.png"
        $err = Invoke-Render @("-weapon", $weapon) $base
        $cells += [pscustomobject]@{ file = $base; label = "base (no camo)"; flag = $err }
        foreach ($camo in $camosToRender) {
            $png = Join-Path $tmp ($camo.ref + ".png")
            $err = Invoke-Render @("-weapon", $weapon, "-camo", $camo.material) $png
            $cells += [pscustomobject]@{ file = $png; label = $camo.ref; flag = $err }
        }
        $png = Join-Path $Out ("camo\" + $weapon + ".png")
        New-Grid -Cells $cells -Columns 4 -Path $png -Title ("camo sheet - " + $weapon + " (stock camotable order)")
        $entries += [pscustomobject]@{ kind = "camo"; name = $weapon; image = $png; cells = $cells.Count; flags = @($cells | Where-Object { $_.flag }).Count }
        if (-not $Quiet) { "camo $weapon : $($cells.Count) cells" }
    }
}

if ($Mode -eq "icons" -or $Mode -eq "all") {
    $iconOut = Join-Path $Out "icons"
    New-Item -ItemType Directory -Force -Path $iconOut | Out-Null
    $cells = @()
    foreach ($weapon in $Weapons) {
        $dir = Join-Path $iconOut $weapon
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
        $err = Invoke-Workbench @("-weapon", $weapon, "-icon", "-out", $dir)
        $png = Join-Path $dir ($weapon + "_icon_cac.png")
        $cells += [pscustomobject]@{ file = $png; label = $weapon; flag = $(if (Test-Path $png) { "" } else { ($err -replace '\s+', ' ').Trim() }) }
    }
    $png = Join-Path $Out "icons.png"
    New-Grid -Cells $cells -Columns 5 -Path $png -Title "CAC icons (workbench icon mode, 4x supersampled)"
    $entries += [pscustomobject]@{ kind = "icons"; name = "all"; image = $png; cells = $cells.Count; flags = @($cells | Where-Object { $_.flag }).Count }
    if (-not $Quiet) { "icons: $($cells.Count) weapons" }
}

if ($Mode -eq "maps" -or $Mode -eq "all") {
    $mapOut = Join-Path $Out "maps"
    New-Item -ItemType Directory -Force -Path $mapOut | Out-Null
    $cells = @()
    if (Test-Path $mapsDir) {
        foreach ($dir in (Get-ChildItem $mapsDir -Directory | Sort-Object Name)) {
            $map = $dir.Name
            $candidates = @("loadscreen_$map", "s1_loadscreen_${map}_dlc", "s1_loadscreen_$map", "preview_$map")
            $png = Join-Path $mapOut ($map + ".png")
            $err = "no loadscreen material found"
            foreach ($name in $candidates) {
                $err = Invoke-Workbench @("-image", $name, "-out", $png)
                if (Test-Path $png) { $err = ""; break }
            }
            $cells += [pscustomobject]@{ file = $png; label = $map; flag = $(if (Test-Path $png) { "" } else { "checkerboard/missing" }) }
        }
    }
    $png = Join-Path $Out "maps.png"
    New-Grid -Cells $cells -Columns 6 -Path $png -Title "MAP SELECT previews (installed maps, loadscreen material)"
    $entries += [pscustomobject]@{ kind = "maps"; name = "all"; image = $png; cells = $cells.Count; flags = @($cells | Where-Object { $_.flag }).Count }
    if (-not $Quiet) { "maps: $($cells.Count) maps" }
}

# one index page, images inline
$html = @("<html><head><meta charset='utf-8'><title>MWX workbench sheets</title>",
          "<style>body{background:#181a1e;color:#ddd;font:14px Segoe UI}img{max-width:100%;border:1px solid #333;margin:6px 0}",
          "h2{border-bottom:1px solid #333}td{padding:2px 10px}.flag{color:#ff6a3d}</style></head><body>",
          ("<h1>MWX workbench sheets</h1><p>generated " + (Get-Date -Format "yyyy-MM-dd HH:mm") + " by tools\sheets\make-sheets.ps1</p>"))
foreach ($e in $entries) {
    $rel = $e.image.Replace($Out + "\", "").Replace("\", "/")
    $html += ("<h2>" + $e.kind + " - " + $e.name + "</h2>")
    $html += ("<p>" + $e.cells + " cells, <span class='flag'>" + $e.flags + " flagged</span></p>")
    $html += ("<img src='" + $rel + "'>")
}
$html += "</body></html>"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
Set-Content -Path (Join-Path $Out "index.html") -Value $html -Encoding UTF8
if (-not $Quiet) { "index: $(Join-Path $Out 'index.html')" }
