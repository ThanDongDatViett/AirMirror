# Draws AirMirror.ico: a phone sending waves to a screen.
param([string]$Out)
Add-Type -AssemblyName System.Drawing
$pngs = foreach ($n in 16, 24, 32, 48, 64, 128, 256) {
    $b = New-Object Drawing.Bitmap $n, $n; $g = [Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $g.ScaleTransform($n / 256, $n / 256)
    function Round($x, $y, $w, $h, $r) { $p = New-Object Drawing.Drawing2D.GraphicsPath; $p.AddArc($x, $y, 2*$r, 2*$r, 180, 90); $p.AddArc($x+$w-2*$r, $y, 2*$r, 2*$r, 270, 90); $p.AddArc($x+$w-2*$r, $y+$h-2*$r, 2*$r, 2*$r, 0, 90); $p.AddArc($x, $y+$h-2*$r, 2*$r, 2*$r, 90, 90); $p.CloseFigure(); $p }
    $bg = New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.Point 0, 0), (New-Object Drawing.Point 256, 256), ([Drawing.Color]::FromArgb(37, 99, 235)), ([Drawing.Color]::FromArgb(13, 148, 136))
    $g.FillPath($bg, (Round 8 8 240 240 56))
    $w = [Drawing.Brushes]::White; $dark = New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(30, 64, 175))
    $g.FillPath($w, (Round 40 62 176 116 16)); $g.FillPath($dark, (Round 54 76 148 88 6))
    $g.FillPath($w, (Round 96 190 64 14 7))
    $g.FillPath($w, (Round 104 84 48 72 10)); $g.FillPath($bg, (Round 111 93 34 50 4))
    $g.Dispose(); $m = New-Object IO.MemoryStream; $b.Save($m, 'Png'); $b.Dispose(); , @($n, $m.ToArray())
}
$s = New-Object IO.MemoryStream; $o = New-Object IO.BinaryWriter $s
$o.Write([uint16]0); $o.Write([uint16]1); $o.Write([uint16]$pngs.Count); $at = 6 + 16 * $pngs.Count
foreach ($p in $pngs) { $o.Write([byte]($p[0] % 256)); $o.Write([byte]($p[0] % 256)); $o.Write([uint16]0); $o.Write([uint16]1); $o.Write([uint16]32); $o.Write([uint32]$p[1].Length); $o.Write([uint32]$at); $at += $p[1].Length }
foreach ($p in $pngs) { $o.Write([byte[]]$p[1]) }
[IO.File]::WriteAllBytes($Out, $s.ToArray())
