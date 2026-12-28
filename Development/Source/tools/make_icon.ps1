Add-Type -AssemblyName System.Drawing

$iconFile = Join-Path $PSScriptRoot '..\assets\jpog-manager.ico'
$tempFolder = Join-Path $env:TEMP ('jpog-icon-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tempFolder | Out-Null

try {
    $sizes = @(16, 24, 32, 48, 64, 128, 256)
    $images = @()
    foreach ($size in $sizes) {
        $bitmap = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.ScaleTransform($size / 256.0, $size / 256.0)

        $forest = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 21, 39, 29))
        $fern = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 185, 211, 137))
        $amber = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 212, 167, 94))
        $ink = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 29, 38, 26))
        $goldPen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 212, 167, 94), 7)
        $innerPen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 104, 139, 77), 3)

        $graphics.FillEllipse($forest, 10, 10, 236, 236)
        $graphics.DrawEllipse($goldPen, 14, 14, 228, 228)
        $graphics.DrawEllipse($innerPen, 24, 24, 208, 208)

        $points = [System.Drawing.Point[]]@(
            [System.Drawing.Point]::new(73, 120), [System.Drawing.Point]::new(38, 96),
            [System.Drawing.Point]::new(56, 133), [System.Drawing.Point]::new(77, 145),
            [System.Drawing.Point]::new(91, 116), [System.Drawing.Point]::new(91, 94),
            [System.Drawing.Point]::new(112, 78), [System.Drawing.Point]::new(148, 80),
            [System.Drawing.Point]::new(169, 96), [System.Drawing.Point]::new(178, 77),
            [System.Drawing.Point]::new(179, 55), [System.Drawing.Point]::new(194, 44),
            [System.Drawing.Point]::new(215, 51), [System.Drawing.Point]::new(230, 51),
            [System.Drawing.Point]::new(237, 64), [System.Drawing.Point]::new(220, 77),
            [System.Drawing.Point]::new(202, 72), [System.Drawing.Point]::new(191, 85),
            [System.Drawing.Point]::new(181, 112), [System.Drawing.Point]::new(169, 124),
            [System.Drawing.Point]::new(171, 157), [System.Drawing.Point]::new(160, 174),
            [System.Drawing.Point]::new(149, 170), [System.Drawing.Point]::new(149, 134),
            [System.Drawing.Point]::new(127, 130), [System.Drawing.Point]::new(120, 164),
            [System.Drawing.Point]::new(109, 177), [System.Drawing.Point]::new(97, 174),
            [System.Drawing.Point]::new(103, 132), [System.Drawing.Point]::new(86, 133)
        )
        $graphics.FillPolygon($fern, $points)
        $graphics.FillEllipse($ink, 211, 58, 7, 7)
        $graphics.FillEllipse($amber, 157, 112, 9, 7)

        $png = Join-Path $tempFolder ("icon-$size.png")
        $bitmap.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
        $images += [pscustomobject]@{ Size = $size; Bytes = [System.IO.File]::ReadAllBytes($png) }
        $graphics.Dispose(); $bitmap.Dispose()
        $forest.Dispose(); $fern.Dispose(); $amber.Dispose(); $ink.Dispose(); $goldPen.Dispose(); $innerPen.Dispose()
    }

    $stream = [System.IO.MemoryStream]::new()
    $writer = [System.IO.BinaryWriter]::new($stream)
    $writer.Write([UInt16]0); $writer.Write([UInt16]1); $writer.Write([UInt16]$images.Count)
    $offset = 6 + (16 * $images.Count)
    foreach ($image in $images) {
        $dimension = if ($image.Size -eq 256) { [byte]0 } else { [byte]$image.Size }
        $writer.Write($dimension); $writer.Write($dimension); $writer.Write([byte]0); $writer.Write([byte]0)
        $writer.Write([UInt16]1); $writer.Write([UInt16]32); $writer.Write([UInt32]$image.Bytes.Length); $writer.Write([UInt32]$offset)
        $offset += $image.Bytes.Length
    }
    foreach ($image in $images) { $writer.Write($image.Bytes) }
    [System.IO.File]::WriteAllBytes((Resolve-Path (Join-Path $PSScriptRoot '..\assets')).Path + '\jpog-manager.ico', $stream.ToArray())
    $writer.Dispose(); $stream.Dispose()
}
finally {
    Remove-Item -LiteralPath $tempFolder -Recurse -Force
}
