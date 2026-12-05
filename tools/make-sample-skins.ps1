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

function Draw-Atlas([string]$Path, [int]$CellWidth, [int]$CellHeight, [string]$FontName, $Colour, [double]$FontScale = 0.78, [int]$Cells = 14, [switch]$Dot) {
    $c = New-Canvas ($CellWidth * $Cells) $CellHeight
    $g = $c.Graphics
    $font = New-Object System.Drawing.Font($FontName, [single]($CellHeight * $FontScale), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $brush = New-Object System.Drawing.SolidBrush($Colour)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $labels = '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'N', 'R', 'D', 'V'
    if ($Dot) { $labels[10] = '.' }   # an atlas of 11 cells: the digits, then the decimal point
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

function Draw-SportFace([string]$Path, [int]$Size, [double]$Max, [double]$Major, [double]$SmallLabel, [double]$Mid, [double]$Minor, [string]$Unit, [double]$UnitSize, [double]$UnitY, $Panel, [double]$RedFrom = -1, [string]$Kind = 'rpm', [string]$RedLayer = '', [switch]$NoMarks, [array]$Labels = @(), [int]$FaceAlpha = 255) {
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
        $face.CenterColor = Color 34 36 42 $FaceAlpha
        $face.SurroundColors = [System.Drawing.Color[]]@((Color 9 10 12 $FaceAlpha))
        # SourceCopy: the face replaces the metal under it (with its alpha), so a see-through face shows the game, not the rim's metal.
        if ($FaceAlpha -lt 255) { $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy }
        $g.FillPath($face, $facePath)
        $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceOver
        $g.DrawEllipse((New-Object System.Drawing.Pen((Color 20 21 25), 2)), [single]$faceX, [single]$faceX, [single]$faceSize, [single]$faceSize)

        # The speedometer's numbers are lighter and smaller than the tachometer's, so that its many numbers do not crowd the dial.
    }

    $noNumbers = ($Kind -eq 'plain')   # a face of ticks only (the boost gauge); $Kind is shadowed by the tick kind inside the loop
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
        if (($kind -eq 'major' -or $kind -eq 'small') -and $RedLayer -ne 'ticks' -and -not $noNumbers) {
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
        # A see-through face gets a see-through square, written over it (SourceCopy) so it is as faint as the face, not darker than it.
        $panelFill = if ($FaceAlpha -lt 255) { [System.Drawing.Color]::FromArgb($FaceAlpha, $Panel.Fill) } else { $Panel.Fill }
        if ($FaceAlpha -lt 255) { $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy }
        $g.FillPath((New-Object System.Drawing.SolidBrush($panelFill)), $round)
        $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceOver
        $g.DrawPath((New-Object System.Drawing.Pen((Color 70 74 84), 2)), $round)
    }
    if ($Unit -and -not $RedLayer) {
        $unitFont = New-Object System.Drawing.Font('Segoe UI', [single]($Size * $UnitSize), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
        $g.DrawString($Unit, $unitFont, (New-Object System.Drawing.SolidBrush((Color 238 240 246))), [single]$r, [single]($Size * $UnitY), $format)
    }
    # Further labels: @{ Text = 'kW'; X = 250; Y = 262; Size = 12 } (pixels from the picture's top-left; the text is centred on X, Y).
    if (-not $RedLayer) {
        foreach ($label in $Labels) {
            $labelFont = New-Object System.Drawing.Font('Segoe UI', [single]$label.Size, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
            $g.DrawString($label.Text, $labelFont, (New-Object System.Drawing.SolidBrush((Color 200 204 214))), [single]$label.X, [single]$label.Y, $format)
        }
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
$faceAlpha = 153   # the black faces are 60 % opaque in both skins (the owner, 2026-12-02); the rim, ticks, numbers and needles stay solid
foreach ($s in $speedScales) {
    Draw-SportFace (Join-Path $normal "speed_face_$($s.Id).png") 240 $s.Max $s.Major $s.Small $s.Mid $s.Minor 'km/h' 0.05 0.885 $null -1 'speed' '' -FaceAlpha $faceAlpha
}
# The tachometer's face without marks, and the digits its numbers are made from (the bold face of the old sport numbers, 23 px, in cells 15 wide).
Draw-SportFace (Join-Path $normal 'rpm_base.png') 320 9 1 0 0.5 0.25 'x1000 r/min' 0.05 0.64 @{ Rect = @(138, 236, 44, 40); Fill = (Color 14 15 18) } -1 'rpm' '' -NoMarks -FaceAlpha $faceAlpha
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

[element.rpm_warn]
type=zone
source=rpm
unit=rpm
centre=394,175
radius=152
thickness=5
max_value=auto
min_angle=-135
max_angle=135
colour=FFD23C
zone_step=500
zone_before=1000
dash=9,6
lit_colour=FFE23A
lit_radius=96
lit_thickness=14
lit_above=1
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
lit_colour=FF2D2D
lit_radius=96
lit_thickness=14
lit_blink=8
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

# ---- pro: one combined dial, with a boost gauge, the tyres' temperatures, a G meter and the engine's power around it ------------------------------------
# The owner's decisions of 2026-11-30 and 2026-12-01: the tachometer is the only dial, at the far right, with the gear in its upper half and the speed in three digits in its lower half
# (no speedometer), and a small power bar under the speed with its figure in kilowatts under the bar. Above it the tyres as a two by two; on its left, top to bottom, a boost gauge and the G meter, together as tall as the dial: a small round boost gauge with
# numbered ticks (only on a car with a turbo, the game's own charge type), the four tyres as a two by two of rounded rectangles marked FL, FR, RL and RR (blue under 60 degrees,
# green to 95, red above), and the G meter on the same dark face as the dials. 480 x 400 pixels.
$pro = Join-Path $out 'pro'
# $faceAlpha (153, 60 % opaque) is set above for the normal skin; 40 % opaque was too faint for the owner (2026-12-02).
Draw-SportFace (Join-Path $pro 'dial_base.png') 320 9 1 0 0.5 0.25 'x1000 r/min' 0.045 0.235 $null -1 'rpm' '' -NoMarks -FaceAlpha $faceAlpha -Labels @(
    @{ Text = 'km/h'; X = 160; Y = 240; Size = 13 })
Draw-Atlas (Join-Path $pro 'scale_digits.png') 15 28 'Segoe UI Black' (Color 255 255 255) 0.82 10
Draw-SportNeedle (Join-Path $pro 'rpm_needle.png') 14 180 34
Draw-SportHub (Join-Path $pro 'rpm_hub.png') 46
Draw-Atlas (Join-Path $pro 'digits_gear.png') 34 48 'Segoe UI' (Color 250 190 60) 0.85
Draw-Atlas (Join-Path $pro 'digits_speed.png') 28 42 'Segoe UI' (Color 240 242 248) 0.865 10
Draw-Atlas (Join-Path $pro 'digits_power.png') 14 22 'Segoe UI' (Color 214 218 228) 0.8 10
Draw-Atlas (Join-Path $pro 'digits_torque.png') 10 16 'Segoe UI' (Color 190 196 210) 0.8 10
# The unit word for the power: a picture of its own, so it goes with the power when the player hides that group (the owner, 2026-12-02).
$kwCanvas = New-Canvas 32 20
$kwFont = New-Object System.Drawing.Font('Segoe UI', [single]14, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$kwFormat = New-Object System.Drawing.StringFormat
$kwFormat.Alignment = 'Center'; $kwFormat.LineAlignment = 'Center'
$kwCanvas.Graphics.DrawString('kW', $kwFont, (New-Object System.Drawing.SolidBrush((Color 200 204 214))), [single]16, [single]10, $kwFormat)
Save-Canvas $kwCanvas (Join-Path $pro 'kw_label.png')
# The unit word for the torque, a small picture of its own.
$nmCanvas = New-Canvas 24 16
$nmFont = New-Object System.Drawing.Font('Segoe UI Semibold', [single]12, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$nmCanvas.Graphics.DrawString('Nm', $nmFont, (New-Object System.Drawing.SolidBrush((Color 190 196 210))), [single]0, [single]0)
Save-Canvas $nmCanvas (Join-Path $pro 'torque_label.png')
# A turbo's picture (the compressor housing and its wheel, as on the owner's reference, 2026-12-01) over the boost face's lower middle, with the unit word under it.
# Drawn as lines and polygons at the size it is used, so it stays crisp; `Word` is bar or psi.
function Add-TurboIcon([string]$Path, [string]$Word) {
    $src = [System.Drawing.Image]::FromFile($Path)
    $bmp = New-Object System.Drawing.Bitmap($src.Width, $src.Height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy   # keep the face's alpha as it is
    $g.DrawImage($src, 0, 0, $src.Width, $src.Height)
    $g.CompositingMode = [System.Drawing.Drawing2D.CompositingMode]::SourceOver
    $src.Dispose()
    $g.SmoothingMode = 'AntiAlias'
    $g.TextRenderingHint = 'AntiAliasGridFit'
    $ink = Color 232 236 244
    $s = [single](40.0 / 850.0)                       # the reference is about 850 units wide; here it is 40 pixels
    $g.TranslateTransform([single]75, [single]101)    # its middle goes to the face's lower middle
    $g.ScaleTransform($s, $s)
    $g.TranslateTransform([single]-490, [single]-490)
    $pen = New-Object System.Drawing.Pen($ink, [single]34)
    $pen.LineJoin = 'Round'
    # the upper pipe: in along the top, round the housing and out to the right
    $g.DrawLine($pen, 66, 215, 490, 215)
    $g.DrawArc($pen, 190, 215, 600, 600, -90, 95)
    $g.DrawLine($pen, 770, 560, 913, 560)
    # the lower pipe: in from the right along the bottom, round the housing and out to the left
    $g.DrawLine($pen, 913, 765, 505, 765)
    $g.DrawArc($pen, 205, 165, 600, 600, 90, 100)
    $g.DrawLine($pen, 215, 415, 66, 415)
    # the wheel: eight blades round a hub
    $brush = New-Object System.Drawing.SolidBrush($ink)
    for ($k = 0; $k -lt 8; $k++) {
        $a = ($k * 45.0 + 8.0) * [Math]::PI / 180.0
        $pts = New-Object 'System.Drawing.PointF[]' 4
        $spec = @(@(60, -10), @(150, -17), @(150, 17), @(60, 10))
        for ($j = 0; $j -lt 4; $j++) {
            $ang = $a + $spec[$j][1] * [Math]::PI / 180.0
            $pts[$j] = New-Object System.Drawing.PointF([single](495 + $spec[$j][0] * [Math]::Cos($ang)), [single](490 + $spec[$j][0] * [Math]::Sin($ang)))
        }
        $g.FillPolygon($brush, $pts)
    }
    $g.DrawEllipse((New-Object System.Drawing.Pen($ink, [single]18)), [single]453, [single]448, [single]84, [single]84)
    $g.FillEllipse($brush, [single]472, [single]467, [single]46, [single]46)
    $g.ResetTransform()
    $font = New-Object System.Drawing.Font('Segoe UI', [single]10, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'
    $g.DrawString($Word, $font, $brush, [single]75, [single]118, $format)
    $g.Dispose()
    $tmp = "$Path.tmp"
    $bmp.Save($tmp, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Move-Item -Force $tmp $Path
}

# The boost gauge: its ticks and numbers are made by the mod from the car's own maximum boost (0 0.5 1.0 1.5 2.0 on a 2.0 car), a needle and a hub.
Draw-SportFace (Join-Path $pro 'boost_face.png') 150 9 1 0 0.5 0.25 '' 0.07 0.68 $null -1 'plain' '' -NoMarks -FaceAlpha $faceAlpha
Copy-Item (Join-Path $pro 'boost_face.png') (Join-Path $pro 'boost_face_psi.png') -Force
Add-TurboIcon (Join-Path $pro 'boost_face.png') 'bar'
Add-TurboIcon (Join-Path $pro 'boost_face_psi.png') 'psi'
Draw-Atlas (Join-Path $pro 'boost_digits.png') 9 14 'Segoe UI' (Color 235 238 245) 0.8 11 -Dot
Draw-SportNeedle (Join-Path $pro 'boost_needle.png') 8 78 12
Draw-SportHub (Join-Path $pro 'boost_hub.png') 22
# The G meter's face: the same dark disc and rim, no ticks; the ring, the cross and the dot are drawn by the mod over it.
Draw-SportFace (Join-Path $pro 'g_face.png') 150 9 1 0 0.5 0.25 '' 0.10 0.075 $null -1 'plain' '' -NoMarks -FaceAlpha $faceAlpha -Labels @(
    @{ Text = '1'; X = 87; Y = 63; Size = 9 }, @{ Text = '3'; X = 103; Y = 47; Size = 9 }, @{ Text = '5G'; X = 120; Y = 31; Size = 8 })
Draw-Atlas (Join-Path $pro 'g_digits.png') 10 15 'Segoe UI' (Color 235 238 245) 0.8 11 -Dot
Draw-Atlas (Join-Path $pro 'tyre_digits.png') 14 23 'Segoe UI' (Color 255 255 255) 0.8 10
# The tyre labels: FL, FR on the top row and RL, RR on the bottom, over the squares the mod colours.
function Draw-TyreLabels([string]$Path) {
    $c = New-Canvas 132 140
    $g = $c.Graphics
    $font = New-Object System.Drawing.Font('Segoe UI', [single]20, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $names = 'FL', 'FR', 'RL', 'RR'
    for ($k = 0; $k -lt 4; $k++) {
        $x = ($k % 2) * 90 + 21
        $y = [Math]::Floor($k / 2) * 77 + 18
        $g.DrawString($names[$k], $font, (New-Object System.Drawing.SolidBrush((Color 0 0 0 150))), [single]($x + 1), [single]($y + 1), $format)
        $g.DrawString($names[$k], $font, (New-Object System.Drawing.SolidBrush((Color 255 255 255))), [single]$x, [single]$y, $format)
    }
    Save-Canvas $c $Path
}
Draw-TyreLabels (Join-Path $pro 'tyre_labels.png')
# The power bar: a dark frame and an orange fill the mod draws part of.
function Draw-PowerBar([string]$Path, [bool]$Fill) {
    $c = New-Canvas 110 8
    $g = $c.Graphics
    $shape = New-Object System.Drawing.Drawing2D.GraphicsPath
    $shape.AddArc(0, 0, 8, 8, 90, 180); $shape.AddArc(102, 0, 8, 8, 270, 180); $shape.CloseFigure()
    if ($Fill) {
        $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush((New-Object System.Drawing.RectangleF(0, 0, 110, 8)), (Color 255 200 70), (Color 255 90 40), 0.0)
        $g.FillPath($brush, $shape)
    } else {
        $g.FillPath((New-Object System.Drawing.SolidBrush((Color 22 24 30 153))), $shape)
        $g.DrawPath((New-Object System.Drawing.Pen((Color 70 74 84), 1.5)), $shape)
    }
    Save-Canvas $c $Path
}
Draw-PowerBar (Join-Path $pro 'power_frame.png') $false
Draw-PowerBar (Join-Path $pro 'power_fill.png') $true
$ini = @'
[skin]
name=Pro
author=Racing Master Mod
description=One combined dial at the far right: the tachometer with the gear in its upper half, the speed in its lower half and a small power bar; the four tyres' temperatures as a two by two above it; and on its left a numbered boost gauge (only on a car with a turbo; a car with a second turbo gets a second gauge above it, from -0.5 to 2.0 bar) over a G meter, together as tall as the dial. Made for the owner's 2026-12-01 design.
size=470x470

[element.dial_base]
type=image
picture=dial_base.png
at=150,150

[element.rpm_scale]
type=scale
source=rpm
unit=rpm
atlas=scale_digits.png
cell=15x28
at=150,150
size=320
centre=310,310
min_angle=-135
max_angle=135
zone_step=500
colour=EB463C
low_part=0.28,0.14
low_part_above=16000

[element.rpm_warn]
type=zone
source=rpm
unit=rpm
centre=310,310
radius=152
thickness=5
max_value=auto
min_angle=-135
max_angle=135
colour=FFD23C
zone_step=500
zone_before=1000
dash=9,6
lit_colour=FFE23A
lit_radius=96
lit_thickness=14
lit_above=1
low_part=0.28,0.14
low_part_above=16000

[element.rpm_zone]
type=zone
source=rpm
unit=rpm
centre=310,310
radius=152
thickness=5
max_value=auto
min_angle=-135
max_angle=135
colour=EB463C
zone_step=500
lit_colour=FF2D2D
lit_radius=96
lit_thickness=14
lit_blink=8
low_part=0.28,0.14
low_part_above=16000

[element.gear]
type=digits
source=gear
atlas=digits_gear.png
cell=34x48
at=293,240

[element.speed_number]
type=digits
source=speed
atlas=digits_speed.png
cell=28x42
at=268,340
digits=3
align=centre

[element.power_frame]
type=image
picture=power_frame.png
at=255,402
requires=power

[element.power_bar]
type=bar
source=power
picture=power_fill.png
at=255,402
max_value=auto
requires=power

[element.power_number]
type=digits
source=power
atlas=digits_power.png
cell=14x22
at=267,412
digits=4
align=centre
requires=power

[element.kw_label]
type=image
picture=kw_label.png
at=318,413
requires=power

[element.torque_number]
type=digits
source=torque
atlas=digits_torque.png
cell=10x16
at=277,438
digits=4
align=centre
requires=power

[element.torque_label]
type=image
picture=torque_label.png
at=325,438
requires=power

[element.rpm_dial]
type=dial
source=rpm
unit=rpm
needle=rpm_needle.png
pivot=7,146
centre=310,310
max_value=auto
min_angle=-135
max_angle=135
smooth=40
low_part=0.28,0.14
low_part_above=16000

[element.rpm_hub]
type=image
picture=rpm_hub.png
at=287,287

[element.boost_face]
type=image
picture=boost_face.png
picture_psi=boost_face_psi.png
at=0,150
requires=boost

[element.boost_scale]
type=scale
source=boost
atlas=boost_digits.png
cell=9x14
at=0,150
size=150
centre=75,225
min_angle=-135
max_angle=135
requires=boost

[element.boost_dial]
type=dial
source=boost
needle=boost_needle.png
pivot=4,66
centre=75,225
max_value=auto
min_angle=-135
max_angle=135
smooth=60
requires=boost

[element.boost_hub]
type=image
picture=boost_hub.png
at=64,214
requires=boost

[element.boost2_face]
type=image
picture=boost_face.png
picture_psi=boost_face_psi.png
at=0,0
requires=boost2

[element.boost2_scale]
type=scale
source=boost2
atlas=boost_digits.png
cell=9x14
at=0,0
size=150
centre=75,75
min_angle=-135
max_angle=135
requires=boost2

[element.boost2_dial]
type=dial
source=boost2
needle=boost_needle.png
pivot=4,66
centre=75,75
max_value=auto
min_angle=-135
max_angle=135
smooth=60
requires=boost2

[element.boost2_hub]
type=image
picture=boost_hub.png
at=64,64
requires=boost2

[element.tyres]
type=tyres
at=244,0
cell=42x63
spacing=14
spacing_x=48
spacing_y=14
radius=9
layout=grid
cold=50
warm=80
hot=99

[element.tyre_labels]
type=image
picture=tyre_labels.png
at=244,0
requires=tyres

[element.g_face]
type=image
picture=g_face.png
at=0,320
requires=g

[element.g_dot]
type=gdot
centre=75,395
radius=58
max_g=5
rings=1,3
dot=6
smooth=60
colour=FFFFFF
ring_colour=96A0B4
[element.tyre_fl_number]
type=digits
source=tyre_fl
atlas=tyre_digits.png
cell=14x23
at=244,33
digits=3
align=centre
requires=tyres

[element.tyre_fr_number]
type=digits
source=tyre_fr
atlas=tyre_digits.png
cell=14x23
at=334,33
digits=3
align=centre
requires=tyres

[element.tyre_rl_number]
type=digits
source=tyre_rl
atlas=tyre_digits.png
cell=14x23
at=244,110
digits=3
align=centre
requires=tyres

[element.tyre_rr_number]
type=digits
source=tyre_rr
atlas=tyre_digits.png
cell=14x23
at=334,110
digits=3
align=centre
requires=tyres

[element.g_lat_number]
type=digits
source=glat
atlas=g_digits.png
cell=10x15
at=19,448
digits=2
decimals=1
align=centre
requires=g

[element.g_fwd_number]
type=digits
source=gfwd
atlas=g_digits.png
cell=10x15
at=109,448
digits=2
decimals=1
align=centre
requires=g
'@
Set-Content -Path (Join-Path $pro 'skin.ini') -Value $ini -Encoding utf8

Write-Host "Sample skins written to $out"
