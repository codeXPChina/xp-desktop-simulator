# 生成安装程序图标：XP 旗标 + 右下角绿色玻璃箭头（2008 千禧未来风）
# 输出 setup_src\setup.ico（256/128/64/48/32/24/16，PNG 压缩帧）
param(
    [string]$SrcIco = "C:\Users\Lenovo\Doubao\chats\2026-12-13\new-chat\XP桌面_完整版\xp\xp.ico",
    [string]$OutIco = "C:\Users\Lenovo\Doubao\chats\2026-12-13\new-chat\XP桌面_完整版\setup_src\setup.ico"
)
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName PresentationCore
Add-Type -AssemblyName WindowsBase

# 1) 取 256×256 / 32bpp 帧
$fs = [IO.File]::OpenRead($SrcIco)
$dec = [System.Windows.Media.Imaging.IconBitmapDecoder]::new($fs,
    [System.Windows.Media.Imaging.BitmapCreateOptions]::PreservePixelFormat,
    [System.Windows.Media.Imaging.BitmapCacheOption]::OnLoad)
$big = $dec.Frames | Where-Object { $_.PixelWidth -eq 256 -and $_.Format.ToString() -eq 'Bgra32' } | Select-Object -First 1
if (-not $big) { $big = $dec.Frames | Where-Object { $_.PixelWidth -eq 256 } | Select-Object -First 1 }
$enc = [System.Windows.Media.Imaging.PngBitmapEncoder]::new()
$enc.Frames.Add([System.Windows.Media.Imaging.BitmapFrame]::Create($big))
$tmp = Join-Path $env:TEMP 'xp_base256.png'
$ms0 = [IO.File]::Create($tmp); $enc.Save($ms0); $ms0.Close()
$fs.Close()

# 2) 画 256 母版
$bmp = New-Object System.Drawing.Bitmap 256, 256
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
$base = [System.Drawing.Image]::FromFile($tmp)
$g.DrawImage($base, 0, 0, 256, 256)

$cx = 191.0; $cy = 193.0; $R = 57.0

function New-Circle($x, $y, $r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $p.AddEllipse([float]($x - $r), [float]($y - $r), [float]($r * 2), [float]($r * 2))
    return $p
}

# 3) 投影（几圈递减的黑色）
for ($i = 7; $i -ge 2; $i--) {
    $p = New-Circle $cx ($cy + 1) ($R + $i)
    $br = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(16, 0, 0, 0))
    $g.FillPath($br, $p); $br.Dispose(); $p.Dispose()
}

# 4) 白色外圈
$ring = New-Circle $cx $cy ($R + 3.5)
$brW = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(245, 255, 255, 255))
$g.FillPath($brW, $ring); $brW.Dispose(); $ring.Dispose()

# 5) 主体：竖向玻璃渐变
$body = New-Circle $cx $cy $R
$rect = New-Object System.Drawing.RectangleF ([float]($cx - $R)), ([float]($cy - $R)), ([float]($R * 2)), ([float]($R * 2))
$lg = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect,
      ([System.Drawing.Color]::FromArgb(255, 214, 255, 176)),
      ([System.Drawing.Color]::FromArgb(255, 8, 74, 10)),
      ([System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$blend = New-Object System.Drawing.Drawing2D.ColorBlend 5
$blend.Colors = @(
    [System.Drawing.Color]::FromArgb(255, 216, 255, 178),
    [System.Drawing.Color]::FromArgb(255, 118, 226, 72),
    [System.Drawing.Color]::FromArgb(255, 46, 176, 32),
    [System.Drawing.Color]::FromArgb(255, 18, 122, 22),
    [System.Drawing.Color]::FromArgb(255, 8, 68, 10)
)
$blend.Positions = @(0.0, 0.26, 0.55, 0.82, 1.0)
$lg.InterpolationColors = $blend
$g.FillPath($lg, $body)
$lg.Dispose()

# 6) 顶部高光（裁剪在圆内）
$st = $g.Save()
$g.SetClip($body)
$glossRect = New-Object System.Drawing.RectangleF ([float]($cx - $R)), ([float]($cy - $R)), ([float]($R * 2)), ([float]($R * 1.05))
$gl = New-Object System.Drawing.Drawing2D.LinearGradientBrush $glossRect,
      ([System.Drawing.Color]::FromArgb(170, 255, 255, 255)),
      ([System.Drawing.Color]::FromArgb(0, 255, 255, 255)),
      ([System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$g.FillEllipse($gl, $cx - $R * 0.86, $cy - $R * 1.02, $R * 1.72, $R * 1.05)
$gl.Dispose()
$g.Restore($st)

# 7) 内圈暗边
$penRim = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(70, 4, 50, 6)), ([float]1.6)
$g.DrawPath($penRim, $body)
$penRim.Dispose()

# 8) 白色向下箭头（带一层深绿投影）
$ap = New-Object System.Drawing.Drawing2D.GraphicsPath
$pts = New-Object 'System.Drawing.PointF[]' 7
$pts[0] = New-Object System.Drawing.PointF ([float]($cx - 12.5)), ([float]($cy - 33))
$pts[1] = New-Object System.Drawing.PointF ([float]($cx + 12.5)), ([float]($cy - 33))
$pts[2] = New-Object System.Drawing.PointF ([float]($cx + 12.5)), ([float]($cy + 1))
$pts[3] = New-Object System.Drawing.PointF ([float]($cx + 28.0)), ([float]($cy + 1))
$pts[4] = New-Object System.Drawing.PointF ([float]($cx)),        ([float]($cy + 35))
$pts[5] = New-Object System.Drawing.PointF ([float]($cx - 28.0)), ([float]($cy + 1))
$pts[6] = New-Object System.Drawing.PointF ([float]($cx - 12.5)), ([float]($cy + 1))
$ap.AddPolygon($pts)
$ap.CloseFigure()

$st2 = $g.Save()
$m = New-Object System.Drawing.Drawing2D.Matrix
$m.Translate(0, 2)
$ap.Transform($m)
$brSh = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(95, 2, 42, 4))
$g.FillPath($brSh, $ap); $brSh.Dispose()
$g.Restore($st2)

$arrowRect = New-Object System.Drawing.RectangleF ([float]($cx - 30)), ([float]($cy - 36)), 60, 74
$ag = New-Object System.Drawing.Drawing2D.LinearGradientBrush $arrowRect,
      ([System.Drawing.Color]::White),
      ([System.Drawing.Color]::FromArgb(255, 226, 255, 222)),
      ([System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$g.FillPath($ag, $ap)
$ag.Dispose()
$ap.Dispose()
$body.Dispose()

$g.Dispose()

# 9) 导出多尺寸并打包成 ICO（PNG 帧）
$master = Join-Path $env:TEMP 'setup_icon_master.png'
$bmp.Save($master, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()

$sizes = @(256, 128, 64, 48, 32, 24, 16)
$png = @{}
$mimg = [System.Drawing.Image]::FromFile($master)
foreach ($s in $sizes) {
    $b = New-Object System.Drawing.Bitmap $s, $s
    $gg = [System.Drawing.Graphics]::FromImage($b)
    $gg.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $gg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $gg.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $gg.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $gg.DrawImage($mimg, 0, 0, $s, $s)
    $ms = New-Object IO.MemoryStream
    $b.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $png[$s] = $ms.ToArray()
    $ms.Dispose()
    if ($s -eq 256 -or $s -eq 48 -or $s -eq 32) { $b.Save((Join-Path $env:TEMP "setupicon_$s.png"), [System.Drawing.Imaging.ImageFormat]::Png) }
    $b.Dispose()
    $gg.Dispose()
}
$mimg.Dispose()

$out = New-Object IO.MemoryStream
$bw = New-Object IO.BinaryWriter($out)
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
foreach ($s in $sizes) {
    $wb = if ($s -ge 256) { 0 } else { $s }
    $bw.Write([byte]$wb); $bw.Write([byte]$wb); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([UInt16]1); $bw.Write([UInt16]32)
    $bw.Write([UInt32]$png[$s].Length); $bw.Write([UInt32]$offset)
    $offset += $png[$s].Length
}
foreach ($s in $sizes) { $bw.Write($png[$s]) }
$bw.Flush()
[IO.File]::WriteAllBytes($OutIco, $out.ToArray())
$bw.Dispose(); $out.Dispose()
"已生成: $OutIco  ($((Get-Item $OutIco).Length) 字节, $($sizes.Count) 帧)"
