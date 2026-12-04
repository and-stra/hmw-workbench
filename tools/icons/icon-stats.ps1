# QUEUE-19 icon mode: luminance/saturation stats of rendered icons (the workbench renderer has no
# Python imaging deps here, so this uses System.Drawing).
#   powershell -File tools\icons\icon-stats.ps1 -Files a.png,b.png
param([string[]]$Files)
Add-Type -AssemblyName System.Drawing
"| file | size | opaque px | mean L | p5 | p50 | p95 | mean sat | bbox w% | bbox h% |"
"|---|---|---|---|---|---|---|---|---|---|"
foreach ($file in $Files) {
    $bmp = New-Object System.Drawing.Bitmap $file
    $luma = New-Object System.Collections.Generic.List[double]
    $sat = New-Object System.Collections.Generic.List[double]
    $minX = $bmp.Width; $minY = $bmp.Height; $maxX = -1; $maxY = -1
    for ($y = 0; $y -lt $bmp.Height; $y++) {
        for ($x = 0; $x -lt $bmp.Width; $x++) {
            $c = $bmp.GetPixel($x, $y)
            if ($c.A -le 128) { continue }
            if ($x -lt $minX) { $minX = $x }
            if ($x -gt $maxX) { $maxX = $x }
            if ($y -lt $minY) { $minY = $y }
            if ($y -gt $maxY) { $maxY = $y }
            $r = $c.R / 255.0; $g = $c.G / 255.0; $b = $c.B / 255.0
            $maxC = [math]::Max($r, [math]::Max($g, $b))
            $minC = [math]::Min($r, [math]::Min($g, $b))
            $luma.Add(0.2126 * $r + 0.7152 * $g + 0.0722 * $b)
            $sat.Add($(if ($maxC -gt 0) { ($maxC - $minC) / $maxC } else { 0 }))
        }
    }
    if ($luma.Count -eq 0) { "| $([IO.Path]::GetFileName($file)) | - | 0 | - | - | - | - | - | - | - |"; $bmp.Dispose(); continue }
    $sorted = $luma | Sort-Object
    $mean = ($luma | Measure-Object -Average).Average
    $p5 = $sorted[[int]([math]::Floor($sorted.Count * 0.05))]
    $p50 = $sorted[[int]([math]::Floor($sorted.Count * 0.50))]
    $p95 = $sorted[[math]::Min($sorted.Count - 1, [int]([math]::Floor($sorted.Count * 0.95)))]
    $meanSat = ($sat | Measure-Object -Average).Average
    $bboxW = ($maxX - $minX + 1) / $bmp.Width * 100
    $bboxH = ($maxY - $minY + 1) / $bmp.Height * 100
    "| $([IO.Path]::GetFileName($file)) | $($bmp.Width)x$($bmp.Height) | $($luma.Count) | $([math]::Round($mean,3)) | $([math]::Round($p5,3)) | $([math]::Round($p50,3)) | $([math]::Round($p95,3)) | $([math]::Round($meanSat,3)) | $([math]::Round($bboxW,1)) | $([math]::Round($bboxH,1)) |"
    $bmp.Dispose()
}