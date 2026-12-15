<#
.SYNOPSIS
    Builds the itch.io page art from the latest style review captures.
.DESCRIPTION
    First render the courts with Tools\CaptureStyle.ps1 -Mode Review -Style <Stadium|AlpineDusk|Classic>.
    Writes cover.jpg (1260x1000), banner.jpg (1920x420), background.jpg (2880x1440) and six
    1920x1080 screenshots to Saved\ItchArt. The menu screenshot comes from the latest
    Tools\SmokeTestPackage.ps1 run. See Planung\ItchPage.md for where each image goes.
    Run with Windows PowerShell 5.1 (System.Drawing).
#>
param([string]$OutDir = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Saved\ItchArt'))
Add-Type -AssemblyName System.Drawing
$project = Split-Path -Parent $PSScriptRoot
$root = Join-Path $project 'Saved\StyleRuns'
function Get-LatestRun($style) {
    $run = Get-ChildItem $root -Directory | Sort-Object Name -Descending |
        Where-Object { Test-Path (Join-Path $_.FullName "Style_${style}_Wall.png") } | Select-Object -First 1
    if (-not $run) { throw "No review capture for $style. Run Tools\CaptureStyle.ps1 -Mode Review -Style $style first." }
    $run.FullName
}
$st = Get-LatestRun 'Stadium'
$al = Get-LatestRun 'AlpineDusk'
$cl = Get-LatestRun 'Classic'
$smoke = Get-ChildItem (Join-Path $project 'Saved\PackageSmoke') -Directory | Sort-Object Name -Descending |
    Where-Object { Test-Path (Join-Path $_.FullName 'restart-fps-kept.png') } | Select-Object -First 1
if (-not $smoke) { throw 'No smoke test screenshots. Run Tools\SmokeTestPackage.ps1 first.' }
New-Item -ItemType Directory -Force $OutDir | Out-Null

$jpg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
function Save-Jpg($bmp, $path, $q = 90) {
    $p = New-Object System.Drawing.Imaging.EncoderParameters 1
    $p.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]$q)
    $bmp.Save($path, $jpg, $p)
}
function New-Canvas($w, $h) {
    $b = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.PixelOffsetMode = 'HighQuality'
    return $b, $g
}
# Draw src scaled to cover (w,h), with focus fx,fy (0..1) choosing the crop centre.
function Draw-Cover($g, $src, $w, $h, $fx = 0.5, $fy = 0.5) {
    $s = [math]::Max($w / $src.Width, $h / $src.Height)
    $cw = $w / $s; $ch = $h / $s
    $cx = [math]::Min([math]::Max($src.Width * $fx - $cw / 2, 0), $src.Width - $cw)
    $cy = [math]::Min([math]::Max($src.Height * $fy - $ch / 2, 0), $src.Height - $ch)
    $g.DrawImage($src, (New-Object System.Drawing.RectangleF 0, 0, $w, $h), (New-Object System.Drawing.RectangleF $cx, $cy, $cw, $ch), 'Pixel')
}
function Fill-Gradient($g, $x, $y, $w, $h, $c1, $c2, $mode) {
    $r = New-Object System.Drawing.Rectangle $x, $y, $w, $h
    $br = New-Object System.Drawing.Drawing2D.LinearGradientBrush $r, $c1, $c2, ([System.Drawing.Drawing2D.LinearGradientMode]$mode)
    $r = New-Object System.Drawing.Rectangle $x, $y, $w, ($h - 1)
    $g.FillRectangle($br, $r); $br.Dispose()
}
# Angled two-tone title like the in-game logo: white PADDLE over cyan LEAGUE, with accent bars.
function Draw-Title($g, $x, $y, $size) {
    $font = New-Object System.Drawing.Font 'Bahnschrift', $size, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $state = $g.Save()
    $g.TranslateTransform($x, $y)
    $m = New-Object System.Drawing.Drawing2D.Matrix 1, 0, -0.18, 1, 0, 0
    $g.MultiplyTransform($m)
    $white = [System.Drawing.Brushes]::White
    $cyan = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 110, 220, 246))
    $shadow = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(140, 0, 8, 20))
    $lh = $size * 0.92
    $fmt = [System.Drawing.StringFormat]::GenericTypographic
    foreach ($o in 4) { $g.DrawString('PADDLE', $font, $shadow, $o, $o, $fmt); $g.DrawString('LEAGUE', $font, $shadow, $o, $lh + $o, $fmt) }
    $g.DrawString('PADDLE', $font, $white, 0, 0, $fmt)
    $g.DrawString('LEAGUE', $font, $cyan, 0, $lh, $fmt)
    $wP = $g.MeasureString('PADDLE', $font, 2000, $fmt).Width
    $wL = $g.MeasureString('LEAGUE', $font, 2000, $fmt).Width
    $t = [math]::Max(3, $size * 0.05)
    $g.FillRectangle($white, -$size * 0.35, $size * 0.22, $size * 0.45, $t)
    $g.FillRectangle($cyan, $wL + $size * 0.08, $lh + $size * 0.72, $size * 0.45, $t)
    $g.Restore($state)
    $font.Dispose(); $cyan.Dispose(); $shadow.Dispose()
    return [math]::Max($wP, $wL)
}
$navy = [System.Drawing.Color]::FromArgb(235, 8, 17, 31)
$clear = [System.Drawing.Color]::FromArgb(0, 8, 17, 31)

# Cover 1260x1000 (itch shows 630x500).
$src = [System.Drawing.Image]::FromFile((Join-Path $al 'Style_AlpineDusk_Blue.png'))
$b, $g = New-Canvas 1260 1000
Draw-Cover $g $src 1260 1000 0.5 0.5
Fill-Gradient $g 0 0 1260 400 $navy $clear 'Vertical'
Fill-Gradient $g 0 820 1260 180 $clear ([System.Drawing.Color]::FromArgb(200, 8, 17, 31)) 'Vertical'
[void](Draw-Title $g 330 28 128)
Save-Jpg $b (Join-Path $OutDir 'cover.jpg') 92
$g.Dispose(); $b.Dispose(); $src.Dispose()

# Banner 1920x420 (shown at page width).
$src = [System.Drawing.Image]::FromFile((Join-Path $st 'Style_Stadium_Wall.png'))
$b, $g = New-Canvas 1920 420
Draw-Cover $g $src 1920 420 0.55 0.47
Fill-Gradient $g 0 0 1100 420 ([System.Drawing.Color]::FromArgb(245, 8, 17, 31)) $clear 'Horizontal'
[void](Draw-Title $g 150 40 150)
Save-Jpg $b (Join-Path $OutDir 'banner.jpg') 90
$g.Dispose(); $b.Dispose(); $src.Dispose()

# Background: Alpine Dusk sky, darkened.
$src = [System.Drawing.Image]::FromFile((Join-Path $al 'Style_AlpineDusk_BallSky.png'))
$b, $g = New-Canvas 2880 1440
Draw-Cover $g $src 2880 1440 0.5 0.5
$dark = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(150, 8, 17, 31))
$g.FillRectangle($dark, 0, 0, 2880, 1440)
$solid = [System.Drawing.Color]::FromArgb(255, 8, 17, 31)
Fill-Gradient $g 0 720 2880 721 $clear $solid 'Vertical'
Fill-Gradient $g 0 0 480 1440 $solid $clear 'Horizontal'
Fill-Gradient $g 2400 0 481 1440 $clear $solid 'Horizontal'
Save-Jpg $b (Join-Path $OutDir 'background.jpg') 85
$g.Dispose(); $b.Dispose(); $src.Dispose()

# Screenshots at 1920x1080.
$shots = [ordered]@{
    '1-stadium-wall-ride'    = Join-Path $st 'Style_Stadium_Wall.png'
    '2-alpine-dusk-dribble'  = Join-Path $al 'Style_AlpineDusk_LowDribble.png'
    '3-stadium-kickoff-car'  = Join-Path $st 'Style_Stadium_Orange.png'
    '4-classic-dribble'      = Join-Path $cl 'Style_Classic_LowDribble.png'
    '5-alpine-dusk-wall'     = Join-Path $al 'Style_AlpineDusk_Wall.png'
}
foreach ($k in $shots.Keys) {
    $src = [System.Drawing.Image]::FromFile($shots[$k])
    $b, $g = New-Canvas 1920 1080
    Draw-Cover $g $src 1920 1080
    Save-Jpg $b (Join-Path $OutDir "$k.jpg") 90
    $g.Dispose(); $b.Dispose(); $src.Dispose()
}
$menu = [System.Drawing.Image]::FromFile((Join-Path $smoke.FullName 'restart-fps-kept.png'))
$b, $g = New-Canvas 1920 1080
$g.DrawImage($menu, 0, 0, 1920, 1080)
# Hide the small FPS counter left on by the smoke test.
$g.DrawImage($menu, (New-Object System.Drawing.RectangleF 1840, 0, 80, 40), (New-Object System.Drawing.RectangleF 1760, 0, 80, 40), 'Pixel')
Save-Jpg $b (Join-Path $OutDir '0-alpine-dusk-menu.jpg') 90
$g.Dispose(); $b.Dispose(); $menu.Dispose()
Get-ChildItem $OutDir | Select-Object Name, Length



