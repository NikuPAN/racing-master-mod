# Draws the sample meter skin (skins\normal) with System.Drawing (GDI+),
# so the PNG files in the repository can be remade at any time and nothing in them is anyone's art.
#
# Usage:  powershell -ExecutionPolicy Bypass -File tools\make-sample-skins.ps1
#
# Only what the game itself shows is drawn (a skin must not show anything else): speed, the
# tachometer and the gear. The tachometer's ticks and numbers are not drawn here: the mod makes them for the range the
# car gets (type=scale, src\meters\rpm_scale.h), from the digits in scale_digits.png.

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'skins'

function New-Canvas([int]$Width, [int]$Height) {
    $bitmap = New-Object System.Drawing.Bitmap($Width, $Height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bitmap)
    $g.SmoothingMode = 'AntiAlias'
    $g.TextRenderingHint = 'AntiAliasGridFit'
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.PixelOffsetMode = 'HighQuality'
    $g.Clear([System.Drawing.Color]::Transparent)
    return @{ Bitmap = $bitmap; Graphics = $g }
}

function Save-Canvas($Canvas, [string]$Path) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $Path) | Out-Null
    $Canvas.Graphics.Dispose()
    $Canvas.Bitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $Canvas.Bitmap.Dispose()
}

function Color([int]$R, [int]$G, [int]$B, [int]$A = 255) { [System.Drawing.Color]::FromArgb($A, $R, $G, $B) }

function Draw-Atlas([string]$Path, [int]$CellWidth, [int]$CellHeight, [string]$FontName, $Colour, [double]$FontScale = 0.78, [int]$Cells = 14) {
    $c = New-Canvas ($CellWidth * $Cells) $CellHeight
    $g = $c.Graphics
    $font = New-Object System.Drawing.Font($FontName, [single]($CellHeight * $FontScale), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $brush = New-Object System.Drawing.SolidBrush($Colour)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $labels = '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'N', 'R', 'D', 'V'
    for ($i = 0; $i -lt $Cells; $i++) {
        $g.DrawString($labels[$i], $font, $brush, (New-Object System.Drawing.RectangleF(($i * $CellWidth), 0, $CellWidth, $CellHeight)), $format)
    }
    Save-Canvas $c $Path
}


# A metal-rimmed black dial in the style of a sports gauge, with big and small numbers and four kinds of tick.
# $Max is the scale's end; a tick is a major one (big number) every $Major, a labelled one (small number) every
# $SmallLabel, a medium one every $Mid and a minor one every $Minor. Angles are -135 to 135, as in skin.ini.
# $Panel draws the dark rectangle a digits element sits on (Rect = x, y, w, h in the face's pixels; Fill = its colour).
function Test-Multiple([double]$Value, [double]$Step) {
    if ($Step -le 0) { return $false }
    $q = $Value / $Step
    return [Math]::Abs($q - [Math]::Round($q)) -lt 1e-6
}

# How far a text, centred on a point, reaches from that point along the direction (dx, dy): so a label can be put inside the ticks
# with a clear gap whatever its width and the side of the dial it is on.
function Get-LabelReach($Graphics, [string]$Text, $Font, [double]$dx, [double]$dy) {
    $size = $Graphics.MeasureString($Text, $Font)
    # MeasureString adds padding around the glyphs; the digits themselves are about 80 % of the width.
    $halfW = $size.Width * 0.40
    $halfH = $size.Height * 0.40
    return [Math]::Abs($dx) * $halfW + [Math]::Abs($dy) * $halfH
}

function Draw-SportFace([string]$Path, [int]$Size, [double]$Max, [double]$Major, [double]$SmallLabel, [double]$Mid, [double]$Minor, [string]$Unit, [double]$UnitSize, [double]$UnitY, $Panel, [double]$RedFrom = -1, [string]$Kind = 'rpm', [string]$RedLayer = '', [switch]$NoMarks) {
    $c = New-Canvas $Size $Size
    $g = $c.Graphics
    $r = $Size / 2.0
    $bezel = $Size * 0.02   # a thin metal rim, like the classic skin's (the owner, 2026-11-29)
    if (-not $RedLayer) {
        # The metal rim: light at the top left, dark at the bottom right.
        $rect = New-Object System.Drawing.RectangleF(1, 1, ($Size - 2), ($Size - 2))
        $metal = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect, (Color 235 237 242), (Color 120 124 134), 45.0)
        $blend = New-Object System.Drawing.Drawing2D.ColorBlend(5)
        $blend.Colors = [System.Drawing.Color[]]@((Color 238 240 245), (Color 168 172 182), (Color 92 96 106), (Color 176 180 190), (Color 226 228 234))
        $blend.Positions = [single[]]@(0.0, 0.3, 0.55, 0.8, 1.0)
        $metal.InterpolationColors = $blend
        $g.FillEllipse($metal, 1, 1, ($Size - 2), ($Size - 2))
        $g.DrawEllipse((New-Object System.Drawing.Pen((Color 60 63 72), 1.5)), 1, 1, ($Size - 2), ($Size - 2))
        # The black face, a little lighter in the middle.
        $faceX = $bezel; $faceSize = $Size - 2 * $bezel
        $facePath = New-Object System.Drawing.Drawing2D.GraphicsPath
        $facePath.AddEllipse([single]$faceX, [single]$faceX, [single]$faceSize, [single]$faceSize)
        $face = New-Object System.Drawing.Drawing2D.PathGradientBrush($facePath)
        $face.CenterColor = Color 34 36 42
        $face.SurroundColors = [System.Drawing.Color[]]@((Color 9 10 12))
        $g.FillPath($face, $facePath)
        $g.DrawEllipse((New-Object System.Drawing.Pen((Color 20 21 25), 2)), [single]$faceX, [single]$faceX, [single]$faceSize, [single]$faceSize)

        # The speedometer's numbers are lighter and smaller than the tachometer's, so that its many numbers do not crowd the dial.
    }

    $bigFont = $null
    $bigNames = if ($Kind -eq 'speed') { @('Segoe UI Semibold') } else { @('Segoe UI Black', 'Segoe UI') }
    $bigSize = if ($Kind -eq 'speed') { 0.056 } else { 0.072 }
    foreach ($name in $bigNames) {
        $f = New-Object System.Drawing.Font($name, [single]($Size * $bigSize), $(if ($Kind -eq 'speed') { [System.Drawing.FontStyle]::Regular } else { [System.Drawing.FontStyle]::Bold }), [System.Drawing.GraphicsUnit]::Pixel)
        if ($f.Name -eq $name) { $bigFont = $f; break }
    }
    if (-not $bigFont) { $bigFont = New-Object System.Drawing.Font('Segoe UI', [single]($Size * $bigSize), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel) }
    $smallFont = New-Object System.Drawing.Font('Segoe UI Semibold', [single]($Size * $(if ($Kind -eq 'speed') { 0.04 } else { 0.046 })), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $bigBrush = New-Object System.Drawing.SolidBrush((Color 246 247 250))
    $smallBrush = New-Object System.Drawing.SolidBrush((Color 200 204 214))
    $redBrush = New-Object System.Drawing.SolidBrush((Color 235 70 60))

    $outer = $r - $bezel - $Size * 0.02
    $steps = if ($NoMarks) { -1 } else { [int][Math]::Round($Max / $Minor) }
    for ($i = 0; $i -le $steps; $i++) {
        $v = $i * $Minor
        $angle = (-135.0 + 270.0 * $v / $Max) * [Math]::PI / 180.0
        $dx = [Math]::Sin($angle); $dy = -[Math]::Cos($angle)
        if (Test-Multiple $v $Major)          { $len = $Size * 0.0425; $w = $Size * 0.011;  $col = Color 248 249 252; $kind = 'major' }
        elseif (Test-Multiple $v $SmallLabel) { $len = $Size * 0.029;  $w = $Size * 0.008;  $col = Color 214 218 228; $kind = 'small' }
        elseif (Test-Multiple $v $Mid)        { $len = $Size * 0.023;  $w = $Size * 0.0065; $col = Color 190 194 204; $kind = 'mid' }
        else                                  { $len = $Size * 0.015;  $w = $Size * 0.005;  $col = Color 150 154 166; $kind = 'minor' }
        $red = ($RedFrom -ge 0) -and ($v -ge $RedFrom - 1e-9)
        if ($red -or $RedLayer) { $col = Color 235 70 60 }
        $pen = New-Object System.Drawing.Pen($col, [single]($w + $(if ($RedLayer) { 0.9 } else { 0.0 })))
        $pen.StartCap = 'Flat'; $pen.EndCap = 'Flat'
        if ($RedLayer -ne 'numbers') { $g.DrawLine($pen, [single]($r + $dx * ($outer - $len)), [single]($r + $dy * ($outer - $len)), [single]($r + $dx * $outer), [single]($r + $dy * $outer)) }
        $pen.Dispose()
        if (($kind -eq 'major' -or $kind -eq 'small') -and $RedLayer -ne 'ticks') {
            $font = if ($kind -eq 'major') { $bigFont } else { $smallFont }
            $text = [string][int][Math]::Round($v)
            $gap = if ($kind -eq 'major') { $Size * 0.012 } else { $Size * 0.008 }   # numbers close to their ticks
            $radius = $outer - $len - $gap - (Get-LabelReach $g $text $font $dx $dy)
            $brush = if ($red -or $RedLayer) { $redBrush } elseif ($kind -eq 'major') { $bigBrush } else { $smallBrush }
            $g.DrawString($text, $font, $brush, [single]($r + $dx * $radius), [single]($r + $dy * $radius), $format)
            if ($RedLayer) {
                foreach ($o in @(@(0.6, 0), @(-0.6, 0), @(0, 0.6), @(0, -0.6))) {
                    $g.DrawString($text, $font, $brush, [single]($r + $dx * $radius + $o[0]), [single]($r + $dy * $radius + $o[1]), $format)
                }
            }
        }
    }
    if ($Panel -and -not $RedLayer) {
        $px = [single]$Panel.Rect[0]; $py = [single]$Panel.Rect[1]; $pw = [single]$Panel.Rect[2]; $ph = [single]$Panel.Rect[3]
        $d = [single]8.0
        $round = New-Object System.Drawing.Drawing2D.GraphicsPath
        $round.AddArc($px, $py, $d, $d, 180, 90)
        $round.AddArc(($px + $pw - $d), $py, $d, $d, 270, 90)
        $round.AddArc(($px + $pw - $d), ($py + $ph - $d), $d, $d, 0, 90)
        $round.AddArc($px, ($py + $ph - $d), $d, $d, 90, 90)
        $round.CloseFigure()
        $g.FillPath((New-Object System.Drawing.SolidBrush($Panel.Fill)), $round)
        $g.DrawPath((New-Object System.Drawing.Pen((Color 70 74 84), 2)), $round)
    }
    if ($Unit -and -not $RedLayer) {
        $unitFont = New-Object System.Drawing.Font('Segoe UI', [single]($Size * $UnitSize), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
        $g.DrawString($Unit, $unitFont, (New-Object System.Drawing.SolidBrush((Color 238 240 246))), [single]$r, [single]($Size * $UnitY), $format)
    }
    Save-Canvas $c $Path
}

# The sport skin's needle: a red tapered blade pointing straight up with a short tail, dark edging, every corner rounded; the pivot
# is at (Width/2, Length - Tail).
function Draw-SportNeedle([string]$Path, [int]$Width, [int]$Length, [int]$Tail) {
    $c = New-Canvas $Width $Length
    $g = $c.Graphics
    $m = [single]3.0
    $pivotY = $Length - $Tail
    $points = [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF(($Width / 2.0), $m)),
        (New-Object System.Drawing.PointF(($Width - $m), ($pivotY - 6))),
        (New-Object System.Drawing.PointF(($Width * 0.8), ($Length - $m))),
        (New-Object System.Drawing.PointF(($Width * 0.2), ($Length - $m))),
        (New-Object System.Drawing.PointF($m, ($pivotY - 6))))
    $edge = New-Object System.Drawing.Pen((Color 120 14 8), [single]4.0)
    $edge.LineJoin = 'Round'
    $g.DrawPolygon($edge, $points)
    $g.FillPolygon((New-Object System.Drawing.SolidBrush((Color 232 40 28))), $points)
    $body = New-Object System.Drawing.Pen((Color 232 40 28), [single]2.0)
    $body.LineJoin = 'Round'
    $g.DrawPolygon($body, $points)
    Save-Canvas $c $Path
}

# A red hub with a black centre, drawn over the needle's pivot.
function Draw-SportHub([string]$Path, [int]$Size) {
    $c = New-Canvas $Size $Size
    $g = $c.Graphics
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 120 14 8))), 1, 1, ($Size - 2), ($Size - 2))
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 226 38 26))), 3, 3, ($Size - 6), ($Size - 6))
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 255 130 110 110))), [single]($Size * 0.25), [single]($Size * 0.16), [single]($Size * 0.35), [single]($Size * 0.2))
    $mid = $Size / 2.0
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 20 10 10))), [single]($mid - 3), [single]($mid - 3), 6, 6)
    Save-Canvas $c $Path
}

# The speedometer scales, by the car's class (the game's class letters C, B and A give the top speed 260, 300 and 360 km/h, the owner,
# 2026-11-29); `Range` is the top speed each scale is for. A number every 20 km/h on 260 and 300 and every 30 on 360.
$speedScales = @(
    @{ Id = '260'; Max = 260; Range = '1-280';    Major = 20; Small = 0; Mid = 10; Minor = 5 },
    @{ Id = '300'; Max = 300; Range = '281-330';  Major = 20; Small = 0; Mid = 10; Minor = 5 },
    @{ Id = '360'; Max = 360; Range = '331-1000'; Major = 30; Small = 0; Mid = 10; Minor = 5 }
)

# One speedometer dial for a scale: shown only for cars whose top speed is in the scale's range.
function Get-SpeedElements($Scale, [string]$Face, [string]$At, [string]$Needle, [string]$Pivot, [string]$Centre) {
    return @"

[element.speed_dial_$($Scale.Id)]
type=dial
source=speed
top_speed_range=$($Scale.Range)
face=$Face
at=$At
needle=$Needle
pivot=$Pivot
centre=$Centre
min_value=0
max_value=$($Scale.Max)
min_angle=-135
max_angle=135
smooth=40

"@
}


# ---- normal: a small speedometer on the left (240 px) and a big tachometer on the right (320 px), thin metal rims, many ticks -------------------
# The speedometer's middle is 30 px above the tachometer's (it was 50 with a 200 px dial; 20 px lower for the 40 px larger one, the owner, 2026-11-30) and the two sit 6 px into each other's squares (240 px, 10 px closer;
# the round dials just touch), so the pair fits the bottom right corner without covering the game's own meters. The speed is a plain white
# number, tight, near the bottom of the dial (classic's number in sport's dense digits). The tachometer's ticks, numbers and red end are not
# pictures: the mod draws them for the range the car gets (type=scale), so only the dial's rim, face and labels are made here.
$normal = Join-Path $out 'normal'
foreach ($s in $speedScales) {
    Draw-SportFace (Join-Path $normal "speed_face_$($s.Id).png") 240 $s.Max $s.Major $s.Small $s.Mid $s.Minor 'km/h' 0.05 0.885 $null -1 'speed'
}
# The tachometer's face without marks, and the digits its numbers are made from (the bold face of the old sport numbers, 23 px, in cells 15 wide).
Draw-SportFace (Join-Path $normal 'rpm_base.png') 320 9 1 0 0.5 0.25 'x1000 r/min' 0.05 0.64 @{ Rect = @(138, 236, 44, 40); Fill = (Color 14 15 18) } -1 'rpm' '' -NoMarks
Draw-Atlas (Join-Path $normal 'scale_digits.png') 15 28 'Segoe UI Black' (Color 255 255 255) 0.82 10
Draw-SportNeedle (Join-Path $normal 'rpm_needle.png') 14 180 34
Draw-SportNeedle (Join-Path $normal 'speed_needle.png') 12 135 26
Draw-SportHub (Join-Path $normal 'rpm_hub.png') 46
Draw-SportHub (Join-Path $normal 'speed_hub.png') 36
# The speed number: 20x39 cells (the 320 px design's 27x52 at the dial's 240/320 ratio), white.
Draw-Atlas (Join-Path $normal 'digits_speed.png') 20 39 'Segoe UI' (Color 240 242 248) 0.865 10
Draw-Atlas (Join-Path $normal 'digits_gear.png') 26 36 'Segoe UI' (Color 250 190 60)
$ini = @'
[skin]
name=Normal
author=Racing Master Mod
description=Two thin-rimmed dials with many ticks: a smaller speedometer on the left with a plain white number, and a big tachometer on the right with the gear. The tachometer's ticks and numbers are made for each car: its gauge ends at the car's rev limit rounded to the nearest 1000 rpm, plus 1000. The speedometer scale follows the car's class (0-260, 0-300 or 0-360 km/h).
size=554x340
'@
foreach ($s in $speedScales) {
    $ini += Get-SpeedElements $s "speed_face_$($s.Id).png" '0,25' 'speed_needle.png' '6,109' '120,145'
}
$ini += @'
[element.speed_number]
type=digits
source=speed
atlas=digits_speed.png
cell=20x39
at=90,191
digits=3
align=centre

[element.speed_hub]
type=image
picture=speed_hub.png
at=102,127

[element.rpm_base]
type=image
picture=rpm_base.png
at=234,15

[element.rpm_scale]
type=scale
source=rpm
unit=rpm
atlas=scale_digits.png
cell=15x28
at=234,15
size=320
centre=394,175
min_angle=-135
max_angle=135
zone_step=500
colour=EB463C
low_part=0.28,0.14
low_part_above=16000

[element.rpm_zone]
type=zone
source=rpm
unit=rpm
centre=394,175
radius=152
thickness=5
max_value=auto
min_angle=-135
max_angle=135
colour=EB463C
zone_step=500
low_part=0.28,0.14
low_part_above=16000

[element.rpm_dial]
type=dial
source=rpm
unit=rpm
needle=rpm_needle.png
pivot=7,146
centre=394,175
max_value=auto
min_angle=-135
max_angle=135
smooth=40
low_part=0.28,0.14
low_part_above=16000

[element.rpm_hub]
type=image
picture=rpm_hub.png
at=371,152

[element.gear]
type=digits
source=gear
atlas=digits_gear.png
cell=26x36
at=381,253
'@
Set-Content -Path (Join-Path $normal 'skin.ini') -Value $ini -Encoding utf8

Write-Host "Sample skin written to $out"
