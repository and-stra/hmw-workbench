# QUEUE-19 icon mode: luminance/saturation stats of icon images (stock MWR icons and our renders).
# Background = alpha <= 128 OR luminance <= 8/255 (the stock icons are RGB on black).
#   powershell -Command "& '.\tools\icons\icon-stats.ps1' -Files 'a.png','b.png'"
param([string[]]$Files)
Add-Type -AssemblyName System.Drawing
"| file | size | opaque px | mean L | p5 | p50 | p95 | mean sat | bbox w% | bbox h% | top/bottom |"
"|---|---|---|---|---|---|---|---|---|---|"
foreach ($file in $Files) {
    $bmp = New-Object System.Drawing.Bitmap $file
    $rect = New-Object System.Drawing.Rectangle 0, 0, $bmp.Width, $bmp.Height
    $data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $bytes = New-Object 'byte[]' ($data.Stride * $data.Height)
    [System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $bytes, 0, $bytes.Length)
    $stride = $data.Stride
    $bmp.UnlockBits($data)

    $luma = New-Object 'double[]' ($bmp.Width * $bmp.Height)
    $n = 0
    $sumSat = 0.0
    $minX = $bmp.Width; $minY = $bmp.Height; $maxX = -1; $maxY = -1
    for ($y = 0; $y -lt $bmp.Height; $y++) {
        $row = $y * $stride
        for ($x = 0; $x -lt $bmp.Width; $x++) {
            $i = $row + $x * 4
            $b = $bytes[$i]; $g = $bytes[$i + 1]; $r = $bytes[$i + 2]; $a = $bytes[$i + 3]
            if ($a -le 128) { continue }
            $L = (0.2126 * $r + 0.7152 * $g + 0.0722 * $b) / 255.0
            if ($L * 255.0 -le 8) { continue }
            if ($x -lt $minX) { $minX = $x }
            if ($x -gt $maxX) { $maxX = $x }
            if ($y -lt $minY) { $minY = $y }
            if ($y -gt $maxY) { $maxY = $y }
            $maxC = [math]::Max($r, [math]::Max($g, $b)) / 255.0
            $minC = [math]::Min($r, [math]::Min($g, $b)) / 255.0
            if ($maxC -gt 0) { $sumSat += ($maxC - $minC) / $maxC }
            $luma[$n++] = $L
        }
    }
    $w = $bmp.Width; $h = $bmp.Height; $bmp.Dispose()
    if ($n -eq 0) { "| $([IO.Path]::GetFileName($file)) | - | 0 | - | - | - | - | - | - | - |"; continue }
    $sorted = New-Object 'double[]' $n
    [Array]::Copy($luma, $sorted, $n)
    [Array]::Sort($sorted)
    $mean = 0.0
    for ($i = 0; $i -lt $n; $i++) { $mean += $sorted[$i] }
    $mean /= $n
    $p5 = $sorted[[int][math]::Floor($n * 0.05)]
    $p50 = $sorted[[int][math]::Floor($n * 0.50)]
    $p95 = $sorted[[math]::Min($n - 1, [int][math]::Floor($n * 0.95))]
    $bboxW = ($maxX - $minX + 1) / $w * 100
    # QUEUE-19 9g: top/bottom lighting ratio = mean L of the alpha bbox's upper third rows vs the
    # lower third rows (per column span inside the silhouette rows).
    $rowSum = New-Object 'double[]' $h
    $rowCount = New-Object 'int[]' $h
    for ($y = 0; $y -lt $h; $y++) {
        $row = $y * $stride
        for ($x = 0; $x -lt $w; $x++) {
            $i = $row + $x * 4
            if ($bytes[$i + 3] -le 128) { continue }
            $Lv = (0.2126 * $bytes[$i + 2] + 0.7152 * $bytes[$i + 1] + 0.0722 * $bytes[$i]) / 255.0
            if ($Lv * 255.0 -le 8) { continue }
            $rowSum[$y] += $Lv
            $rowCount[$y]++
        }
    }
    $bboxH0 = $maxY - $minY + 1
    $third = [int][math]::Max(1, [math]::Floor($bboxH0 / 3))
    $topSum = 0.0; $topCount = 0; $bottomSum = 0.0; $bottomCount = 0
    for ($y = $minY; $y -lt $minY + $third; $y++) { $topSum += $rowSum[$y]; $topCount += $rowCount[$y] }
    for ($y = $maxY - $third + 1; $y -le $maxY; $y++) { $bottomSum += $rowSum[$y]; $bottomCount += $rowCount[$y] }
    $topMean = if ($topCount -gt 0) { $topSum / $topCount } else { 0 }
    $bottomMean = if ($bottomCount -gt 0) { $bottomSum / $bottomCount } else { 0 }
    $ratio = if ($bottomMean -gt 0.0001) { $topMean / $bottomMean } else { 0 }
    $bboxH = ($maxY - $minY + 1) / $h * 100
    "| $([IO.Path]::GetFileName($file)) | ${w}x${h} | $n | $([math]::Round($mean,3)) | $([math]::Round($p5,3)) | $([math]::Round($p50,3)) | $([math]::Round($p95,3)) | $([math]::Round($sumSat / $n,3)) | $([math]::Round($bboxW,1)) | $([math]::Round($bboxH,1)) | $([math]::Round($ratio,2)) |"
}



