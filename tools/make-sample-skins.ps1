# Draws the sample meter skin into skins\classic with System.Drawing (GDI+),
# so the PNG files in the repository can be remade at any time and nothing in them is anyone's art.
#
# Usage:  powershell -ExecutionPolicy Bypass -File tools\make-sample-skins.ps1
#
# Only what the game itself shows is drawn (a skin must not show anything else): speed, the
# tachometer's fraction and the gear. The tachometer carries no numbers, because the game's own
# meter gives no number of revolutions to copy.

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

# A dial face: a dark disc with a rim, ticks and, when $Numbers is given, a number at each long tick.
# Angles are degrees clockwise from straight up, the same as skin.ini's min_angle and max_angle.
function Draw-Face([string]$Path, [int]$Size, [double]$MinAngle, [double]$MaxAngle, [int]$Ticks, [int]$LongEvery, $Numbers, [double]$RedFrom, [string]$Caption = '') {
    $c = New-Canvas $Size $Size
    $g = $c.Graphics
    $mid = $Size / 2.0
    $disc = New-Object System.Drawing.SolidBrush((Color 18 20 26 235))
    $g.FillEllipse($disc, 2, 2, $Size - 4, $Size - 4)
    $rim = New-Object System.Drawing.Pen((Color 90 96 110), 3)
    $g.DrawEllipse($rim, 3, 3, $Size - 6, $Size - 6)
    $inner = New-Object System.Drawing.Pen((Color 40 44 54), 2)
    $g.DrawEllipse($inner, 9, 9, $Size - 18, $Size - 18)
    $font = New-Object System.Drawing.Font('Segoe UI Semibold', [single]($Size * 0.062), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'
    $format.LineAlignment = 'Center'
    for ($i = 0; $i -le $Ticks; $i++) {
        $t = $i / $Ticks
        $angle = ($MinAngle + ($MaxAngle - $MinAngle) * $t) * [Math]::PI / 180.0
        $dx = [Math]::Sin($angle); $dy = -[Math]::Cos($angle)
        $long = ($i % $LongEvery) -eq 0
        $r1 = $mid - $Size * 0.045
        $r0 = $r1 - $Size * $(if ($long) { 0.075 } else { 0.04 })
        $red = ($RedFrom -ge 0) -and ($t -ge $RedFrom)
        $colour = if ($red) { Color 235 70 60 } else { Color 210 214 224 }
        $pen = New-Object System.Drawing.Pen($colour, $(if ($long) { [single]($Size * 0.012) } else { [single]($Size * 0.007) }))
        $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
        $g.DrawLine($pen, [single]($mid + $dx * $r0), [single]($mid + $dy * $r0), [single]($mid + $dx * $r1), [single]($mid + $dy * $r1))
        $pen.Dispose()
        if ($long -and $Numbers -and $Numbers.Count -gt ($i / $LongEvery)) {
            $rn = $r0 - $Size * 0.075
            $brush = New-Object System.Drawing.SolidBrush((Color 235 238 245))
            $g.DrawString([string]$Numbers[[int]($i / $LongEvery)], $font, $brush, [single]($mid + $dx * $rn), [single]($mid + $dy * $rn), $format)
            $brush.Dispose()
        }
    }
    if ($Caption) {
        # What the numbers mean, under the middle of the dial (for the tachometer: "x1000 rpm").
        $captionFont = New-Object System.Drawing.Font('Segoe UI', [single]($Size * 0.052), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
        $g.DrawString($Caption, $captionFont, (New-Object System.Drawing.SolidBrush((Color 170 176 190))), [single]$mid, [single]($mid + $Size * 0.17), $format)
    }
    Save-Canvas $c $Path
}

# A needle that points straight up, with its pivot at (Width/2, Length - Hub): a tapered blade and a short tail.
function Draw-Needle([string]$Path, [int]$Width, [int]$Length, [int]$Tail, $Colour) {
    $c = New-Canvas $Width $Length
    $g = $c.Graphics
    $tip = New-Object System.Drawing.PointF(($Width / 2.0), 1)
    $pivotY = $Length - $Tail
    $points = [System.Drawing.PointF[]]@(
        $tip,
        (New-Object System.Drawing.PointF(($Width - 1), $pivotY)),
        (New-Object System.Drawing.PointF(($Width * 0.75), ($Length - 1))),
        (New-Object System.Drawing.PointF(($Width * 0.25), ($Length - 1))),
        (New-Object System.Drawing.PointF(1, $pivotY)))
    $g.FillPolygon((New-Object System.Drawing.SolidBrush($Colour)), $points)
    Save-Canvas $c $Path
}

# Twelve digit cells in one row: 0 to 9, N, R.
function Draw-Atlas([string]$Path, [int]$CellWidth, [int]$CellHeight, [string]$FontName, $Colour) {
    $c = New-Canvas ($CellWidth * 12) $CellHeight
    $g = $c.Graphics
    $font = New-Object System.Drawing.Font($FontName, [single]($CellHeight * 0.78), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $brush = New-Object System.Drawing.SolidBrush($Colour)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $labels = '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'N', 'R'
    for ($i = 0; $i -lt 12; $i++) {
        $g.DrawString($labels[$i], $font, $brush, (New-Object System.Drawing.RectangleF(($i * $CellWidth), 0, $CellWidth, $CellHeight)), $format)
    }
    Save-Canvas $c $Path
}

# A round hub cap for the middle of a dial: drawn after the needle so the needle seems to turn under it.
function Draw-Cap([string]$Path, [int]$Size) {
    $c = New-Canvas $Size $Size
    $g = $c.Graphics
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 60 66 80))), 1, 1, ($Size - 2), ($Size - 2))
    $g.FillEllipse((New-Object System.Drawing.SolidBrush((Color 18 20 26))), 4, 4, ($Size - 8), ($Size - 8))
    $g.DrawEllipse((New-Object System.Drawing.Pen((Color 120 126 140), 1.5)), 1, 1, ($Size - 2), ($Size - 2))
    Save-Canvas $c $Path
}

# ---- classic: a small speed dial with its number, a big tachometer with the gear in its hub ------------------------
$classic = Join-Path $out 'classic'
# The speedometer is the small dial (200 px) and the tachometer the big one (300 px): the owner's choice, 2026-11-28.
Draw-Face (Join-Path $classic 'speed_face.png') 200 -135 135 28 4 @(0, 40, 80, 120, 160, 200, 240, 280) -1
# The tachometer: 0 to 9 (x1000 rpm) over the same 270 degrees; the red zone at the rev limit is a skin element of its
# own (rpm_zone), drawn by the mod where the player's rev limit is, so the face carries no red of its own.
Draw-Face (Join-Path $classic 'rpm_face.png') 300 -135 135 18 2 @(0, 1, 2, 3, 4, 5, 6, 7, 8, 9) -1 'x1000 rpm'
Draw-Needle (Join-Path $classic 'speed_needle.png') 12 86 18 (Color 240 90 50)
Draw-Needle (Join-Path $classic 'rpm_needle.png') 14 132 24 (Color 240 90 50)
Draw-Atlas (Join-Path $classic 'digits_big.png') 24 36 'Segoe UI' (Color 240 242 248)
Draw-Cap (Join-Path $classic 'cap_big.png') 30
Draw-Cap (Join-Path $classic 'cap_small.png') 22
Draw-Atlas (Join-Path $classic 'digits_gear.png') 30 44 'Segoe UI' (Color 250 205 80)
$ini = @'
[skin]
name=Classic
author=Racing Master Mod
description=Two round dials: a small speedometer with its number on the left, a big tachometer on the right with the gear in its middle.
size=540x310

[element.speed_dial]
type=dial
source=speed
face=speed_face.png
at=0,55
needle=speed_needle.png
pivot=6,68
centre=100,155
min_value=0
max_value=280
min_angle=-135
max_angle=135

[element.speed_cap]
type=image
picture=cap_small.png
at=89,144

[element.speed_number]
type=digits
source=speed
atlas=digits_big.png
cell=24x36
at=64,207
digits=3

[element.rpm_dial]
type=dial
source=rpm
unit=rpm
face=rpm_face.png
at=240,5
needle=rpm_needle.png
pivot=7,108
centre=390,155
max_value=9000
min_angle=-135
max_angle=135

[element.rpm_zone]
type=zone
source=rpm
unit=rpm
centre=390,155
radius=114
thickness=7
max_value=9000
min_angle=-135
max_angle=135
colour=EB463C
zone_width=1000

[element.rpm_cap]
type=image
picture=cap_big.png
at=375,140

[element.gear]
type=digits
source=gear
atlas=digits_gear.png
cell=30x44
at=375,217
'@
Set-Content -Path (Join-Path $classic 'skin.ini') -Value $ini -Encoding utf8

Write-Host "Sample skins written to $out"
