# Draws the sample meter skins (skins\classic and skins\sport) with System.Drawing (GDI+),
# so the PNG files in the repository can be remade at any time and nothing in them is anyone's art.
#
# Usage:  powershell -ExecutionPolicy Bypass -File tools\make-sample-skins.ps1
#
# Only what the game itself shows is drawn (a skin must not show anything else): speed, the
# tachometer and the gear. The tachometer has five scales (0-9, 0-12, 0-15, 0-18 and 0-24 thousand rpm), each
# with `rev_limit_range`, so the dial that fits the car's own rev limit is the one shown.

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
function Draw-Face([string]$Path, [int]$Size, [double]$MinAngle, [double]$MaxAngle, [int]$Ticks, [int]$LongEvery, $Numbers, [double]$RedFrom, [string]$Caption = '', [string]$RedLayer = '', [double]$FontFraction = 0.062) {
    $c = New-Canvas $Size $Size
    $g = $c.Graphics
    $mid = $Size / 2.0
    # With $RedLayer only the ticks and numbers are drawn, all in red and a little fatter: the mod shows that picture inside the red band
    # only, over the white ones, so the numbers and ticks beyond the band's start turn red.
    if (-not $RedLayer) {
        $disc = New-Object System.Drawing.SolidBrush((Color 18 20 26 235))
        $g.FillEllipse($disc, 2, 2, $Size - 4, $Size - 4)
        $rim = New-Object System.Drawing.Pen((Color 90 96 110), 3)
        $g.DrawEllipse($rim, 3, 3, $Size - 6, $Size - 6)
        $inner = New-Object System.Drawing.Pen((Color 40 44 54), 2)
        $g.DrawEllipse($inner, 9, 9, $Size - 18, $Size - 18)
    }
    $extra = if ($RedLayer) { 0.9 } else { 0.0 }
    $font = New-Object System.Drawing.Font('Segoe UI Semibold', [single]($Size * $FontFraction), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'
    $format.LineAlignment = 'Center'
    for ($i = 0; $i -le $Ticks; $i++) {
        $t = $i / $Ticks
        $angle = ($MinAngle + ($MaxAngle - $MinAngle) * $t) * [Math]::PI / 180.0
        $dx = [Math]::Sin($angle); $dy = -[Math]::Cos($angle)
        $long = ($i % $LongEvery) -eq 0
        $r1 = $mid - $Size * 0.045
        $r0 = $r1 - $Size * $(if ($long) { 0.0375 } else { 0.02 })
        $red = ($RedFrom -ge 0) -and ($t -ge $RedFrom - 1e-9)
        $colour = if ($red -or $RedLayer) { Color 235 70 60 } else { Color 210 214 224 }
        $pen = New-Object System.Drawing.Pen($colour, $(if ($long) { [single]($Size * 0.0085 + $extra) } else { [single]($Size * 0.005 + $extra) }))
        $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
        if ($RedLayer -ne 'numbers') { $g.DrawLine($pen, [single]($mid + $dx * $r0), [single]($mid + $dy * $r0), [single]($mid + $dx * $r1), [single]($mid + $dy * $r1)) }
        $pen.Dispose()
        if ($long -and $Numbers -and $Numbers.Count -gt ($i / $LongEvery) -and $RedLayer -ne 'ticks') {
            $rn = $r0 - $Size * 0.022 - (Get-LabelReach $g ([string]$Numbers[[int]($i / $LongEvery)]) $font $dx $dy)
            $brush = New-Object System.Drawing.SolidBrush($(if ($red -or $RedLayer) { Color 235 70 60 } else { Color 235 238 245 }))
            $g.DrawString([string]$Numbers[[int]($i / $LongEvery)], $font, $brush, [single]($mid + $dx * $rn), [single]($mid + $dy * $rn), $format)
            if ($RedLayer) {
                foreach ($o in @(@(0.6, 0), @(-0.6, 0), @(0, 0.6), @(0, -0.6))) {
                    $g.DrawString([string]$Numbers[[int]($i / $LongEvery)], $font, $brush, [single]($mid + $dx * $rn + $o[0]), [single]($mid + $dy * $rn + $o[1]), $format)
                }
            }
            $brush.Dispose()
        }
    }
    if ($Caption -and -not $RedLayer) {
        # What the numbers mean, under the middle of the dial (for the tachometer: "x1000 rpm").
        $captionFont = New-Object System.Drawing.Font('Segoe UI', [single]($Size * 0.052), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
        $g.DrawString($Caption, $captionFont, (New-Object System.Drawing.SolidBrush((Color 170 176 190))), [single]$mid, [single]($mid + $Size * 0.17), $format)
    }
    Save-Canvas $c $Path
}

# A needle that points straight up, with its pivot at (Width/2, Length - Tail): a tapered blade and a short tail, every corner
# rounded (the outline is drawn again with a round join in the needle's own colour).
function Draw-Needle([string]$Path, [int]$Width, [int]$Length, [int]$Tail, $Colour) {
    $c = New-Canvas $Width $Length
    $g = $c.Graphics
    $outline = [single]3.0
    $m = [single]($outline / 2.0 + 0.5)
    $pivotY = $Length - $Tail
    $points = [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF(($Width / 2.0), $m)),
        (New-Object System.Drawing.PointF(($Width - $m), $pivotY)),
        (New-Object System.Drawing.PointF(($Width * 0.75), ($Length - $m))),
        (New-Object System.Drawing.PointF(($Width * 0.25), ($Length - $m))),
        (New-Object System.Drawing.PointF($m, $pivotY)))
    $g.FillPolygon((New-Object System.Drawing.SolidBrush($Colour)), $points)
    $pen = New-Object System.Drawing.Pen($Colour, $outline)
    $pen.LineJoin = 'Round'
    $g.DrawPolygon($pen, $points)
    Save-Canvas $c $Path
}

# Fourteen digit cells in one row: 0 to 9, N, R, D (a car with one forward gear), V (a variable gearbox).
# $FontScale: the font size as a share of the cell height (the digit itself is about 0.7 of the font size tall).
function Draw-Atlas([string]$Path, [int]$CellWidth, [int]$CellHeight, [string]$FontName, $Colour, [double]$FontScale = 0.78) {
    $c = New-Canvas ($CellWidth * 14) $CellHeight
    $g = $c.Graphics
    $font = New-Object System.Drawing.Font($FontName, [single]($CellHeight * $FontScale), [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
    $brush = New-Object System.Drawing.SolidBrush($Colour)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = 'Center'; $format.LineAlignment = 'Center'
    $labels = '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'N', 'R', 'D', 'V'
    for ($i = 0; $i -lt 14; $i++) {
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

function Draw-SportFace([string]$Path, [int]$Size, [double]$Max, [double]$Major, [double]$SmallLabel, [double]$Mid, [double]$Minor, [string]$Unit, [double]$UnitSize, [double]$UnitY, $Panel, [double]$RedFrom = -1, [string]$Kind = 'rpm', [string]$RedLayer = '') {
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
    $steps = [int][Math]::Round($Max / $Minor)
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

# The tachometer scales. Ends in thousands of rpm; the rev limit range (rpm) each one is for follows the previous one's
# without a gap, with 100 rpm to spare at the top of the first three because the game's own number is a float.
# The red band is the mod's own element (zone_step=500): it starts at the 500 rpm mark just below the car's rev limit and runs to the
# end of the dial (the owner, 2026-11-29: a 7300 limit on a 0-9000 dial gives 7000 to 9000), so the faces carry no red of their own.
# Classic labels every 1000 rpm up to 15 and every 2000 on the 24 scale; Sport labels every 1000 (up to 12) or 2000 (15, 24),
# every number the same size.
$classicScales = @(
    @{ Id = '9';   Max = 9;  Range = '1-9100';      LabelStep = 1000; TickStep = 500; Numbers = @(0..9);   Ticks = 18; LongEvery = 2 },
    @{ Id = '12'; Max = 12; Range = '9101-12100';  LabelStep = 1000; TickStep = 500; Numbers = @(0..12);  Ticks = 24; LongEvery = 2 },
    @{ Id = '15'; Max = 15; Range = '12101-15100'; LabelStep = 1000; TickStep = 500; Numbers = @(0..15);  Ticks = 30; LongEvery = 2 },
    @{ Id = '18'; Max = 18; Range = '15101-18100'; LabelStep = 2000; TickStep = 1000; Numbers = @(0, 2, 4, 6, 8, 10, 12, 14, 16, 18); Ticks = 18; LongEvery = 2 },
    @{ Id = '24'; Max = 24; Range = '18101-40000'; LabelStep = 2000; TickStep = 1000; Numbers = @(0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24); Ticks = 24; LongEvery = 2 }
)
$sportScales = @(
    @{ Id = '9';   Max = 9;  Range = '1-9100';      LabelStep = 1000; TickStep = 250; Major = 1; Mid = 0.5; Minor = 0.25 },
    @{ Id = '12'; Max = 12; Range = '9101-12100';  LabelStep = 1000; TickStep = 250; Major = 1; Mid = 0.5; Minor = 0.25 },
    @{ Id = '15'; Max = 15; Range = '12101-15100'; LabelStep = 2000; TickStep = 500; Major = 2; Mid = 1;   Minor = 0.5 },
    @{ Id = '18'; Max = 18; Range = '15101-18100'; LabelStep = 2000; TickStep = 500; Major = 2; Mid = 1;   Minor = 0.5 },
    @{ Id = '24'; Max = 24; Range = '18101-40000'; LabelStep = 2000; TickStep = 500; Major = 2; Mid = 1;   Minor = 0.5 }
)

# The speedometer scales, by the car's top speed in km/h (the game has four classes of car; the slowest, rally cars, need 240, the
# sport and performance classes 320 and the race class 420). `Range` is the top speed each scale is for.
# The owner's scales (2026-11-29): Sport 0-260, Performance 0-300, Extreme 0-360, so the needle reaches the end of the numbers sooner. A number every 20 km/h
# on the 260 and 300 scales and every 30 on the 360 scale, the same on both skins. The game's class letter
# C, B and A gives the top speed 260, 300 and 360; a car with no class read is guessed from its speed (300, then 360 past 330 km/h).
$classicSpeedScales = @(
    @{ Id = '260'; Max = 260; Range = '1-280';    Numbers = @(0, 20, 40, 60, 80, 100, 120, 140, 160, 180, 200, 220, 240, 260); Ticks = 26; LongEvery = 2; Font = 0.05 },
    @{ Id = '300'; Max = 300; Range = '281-330';  Numbers = @(0, 20, 40, 60, 80, 100, 120, 140, 160, 180, 200, 220, 240, 260, 280, 300); Ticks = 30; LongEvery = 2; Font = 0.05 },
    @{ Id = '360'; Max = 360; Range = '331-1000'; Numbers = @(0, 30, 60, 90, 120, 150, 180, 210, 240, 270, 300, 330, 360);               Ticks = 36; LongEvery = 3; Font = 0.05 }
)
$sportSpeedScales = @(
    @{ Id = '260'; Max = 260; Range = '1-280';    Major = 20; Small = 0; Mid = 10; Minor = 5 },
    @{ Id = '300'; Max = 300; Range = '281-330';  Major = 20; Small = 0; Mid = 10; Minor = 5 },
    @{ Id = '360'; Max = 360; Range = '331-1000'; Major = 30; Small = 0; Mid = 10; Minor = 5 }
)

# One tachometer dial and its red band for a scale, as the text of skin.ini. The dial and the band are shown only for cars whose
# rev limit is in the scale's range.
# The needles follow their value with a time constant (smooth=, milliseconds): the rpm's 80 ms and the speed's 40 ms keep a shaking engine (tyres burning
# out before a start, the limiter) from shaking the needle.
function Get-TachElements($Scale, [string]$Face, [string]$At, [string]$Needle, [string]$Pivot, [string]$Centre, [int]$ZoneRadius, [int]$ZoneThickness) {
    $id = $Scale.Id
    $maxValue = [int]($Scale.Max * 1000)
    return @"

[element.rpm_dial_$id]
type=dial
source=rpm
unit=rpm
rev_limit_range=$($Scale.Range)
face=$Face
at=$At
needle=$Needle
pivot=$Pivot
centre=$Centre
max_value=$maxValue
min_angle=-135
max_angle=135
smooth=40

[element.rpm_zone_$id]
type=zone
source=rpm
unit=rpm
rev_limit_range=$($Scale.Range)
picture=$($Face -replace 'rpm_face_', 'rpm_red_ticks_')
at=$At
zone_snap=$($Scale.TickStep)
centre=$Centre
radius=$ZoneRadius
thickness=$ZoneThickness
max_value=$maxValue
min_angle=-135
max_angle=135
colour=EB463C
zone_step=500

[element.rpm_zone_nums_$id]
type=zone
source=rpm
unit=rpm
rev_limit_range=$($Scale.Range)
picture=$($Face -replace 'rpm_face_', 'rpm_red_numbers_')
at=$At
zone_arc=0
zone_snap=$($Scale.LabelStep)
centre=$Centre
radius=$ZoneRadius
thickness=$ZoneThickness
max_value=$maxValue
min_angle=-135
max_angle=135
colour=EB463C
zone_step=500

"@
}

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

# ---- classic: a small speedometer on the left, with its number, and a big tachometer on the right with the gear in its hub --------
$classic = Join-Path $out 'classic'
# The speedometer is the small dial (200 px) and the tachometer the big one (300 px): the owner's choice, 2026-11-28. Since
# 2026-11-29 the speedometer is on the left (the owner, 2026-11-30: speed left, revs right) and sits right against the tachometer, its middle 50 px above the tachometer's, so the
# pair fits the bottom right corner without covering the game's own meters.
foreach ($s in $classicSpeedScales) {
    Draw-Face (Join-Path $classic "speed_face_$($s.Id).png") 200 -135 135 $s.Ticks $s.LongEvery $s.Numbers -1 '' '' $s.Font
}
# The tachometer: one face per scale, over the same 270 degrees; the red band is a skin element of its own (rpm_zone_*), drawn by the mod.
foreach ($s in $classicScales) {
    Draw-Face (Join-Path $classic "rpm_face_$($s.Id).png") 300 -135 135 $s.Ticks $s.LongEvery $s.Numbers -1 'x1000 rpm'
    # The same numbers and ticks in red: shown by the zone, inside the red band only.
    Draw-Face (Join-Path $classic "rpm_red_ticks_$($s.Id).png") 300 -135 135 $s.Ticks $s.LongEvery $s.Numbers -1 '' 'ticks'
    Draw-Face (Join-Path $classic "rpm_red_numbers_$($s.Id).png") 300 -135 135 $s.Ticks $s.LongEvery $s.Numbers -1 '' 'numbers'
}
# Needles reach 20 px further than before, over the numbers and the inner ends of the ticks, with rounded edges.
Draw-Needle (Join-Path $classic 'speed_needle.png') 12 106 18 (Color 240 90 50)
Draw-Needle (Join-Path $classic 'rpm_needle.png') 14 152 24 (Color 240 90 50)
Draw-Atlas (Join-Path $classic 'digits_big.png') 24 36 'Segoe UI' (Color 240 242 248)
Draw-Cap (Join-Path $classic 'cap_big.png') 30
Draw-Cap (Join-Path $classic 'cap_small.png') 22
Draw-Atlas (Join-Path $classic 'digits_gear.png') 30 44 'Segoe UI' (Color 250 205 80)
$ini = @'
[skin]
name=Classic
author=Racing Master Mod
description=Two round dials: a small speedometer with its number on the left, and a big tachometer on the right with the gear in its middle. The tachometer scale follows the car's rev limit (0-9, 0-12, 0-15, 0-18 or 0-24 thousand rpm) and the speedometer scale the car's class (0-260, 0-300 or 0-360 km/h).
size=510x310
'@
foreach ($s in $classicSpeedScales) {
    $ini += Get-SpeedElements $s "speed_face_$($s.Id).png" '0,5' 'speed_needle.png' '6,88' '100,105'
}
$ini += @'
[element.speed_cap]
type=image
picture=cap_small.png
at=89,94

[element.speed_number]
type=digits
source=speed
atlas=digits_big.png
cell=24x36
at=64,157
digits=3
align=centre
'@
foreach ($s in $classicScales) {
    $ini += Get-TachElements $s "rpm_face_$($s.Id).png" '204,5' 'rpm_needle.png' '7,128' '354,155' 125 7
}
$ini += @'
[element.rpm_cap]
type=image
picture=cap_big.png
at=339,140

[element.gear]
type=digits
source=gear
atlas=digits_gear.png
cell=30x44
at=339,217
'@
Set-Content -Path (Join-Path $classic 'skin.ini') -Value $ini -Encoding utf8

# ---- sport: a big tachometer (320 px) and a smaller speedometer (200 px, as in classic) with a thin rim, many ticks and a readout;
# the speedometer on the left, its middle 50 px above the tachometer's; its readout follows the 320 px design at the 200/320 ratio (the owner, 2026-11-30) ----------
$sport = Join-Path $out 'sport'
# Speed: big numbers every 40 (60 on the 0-420 scale), small ones in between, a medium tick every 10 and a minor one every 5.
foreach ($s in $sportSpeedScales) {
    Draw-SportFace (Join-Path $sport "speed_face_$($s.Id).png") 200 $s.Max $s.Major $s.Small $s.Mid $s.Minor 'km/h' 0.05 0.885 @{ Rect = @(72, 140, 56, 29); Fill = (Color 150 168 70) } -1 'speed'
}
# The tachometer: every number the same size (every 1000 rpm up to 12, every 2000 on 15 and 24).
foreach ($s in $sportScales) {
    Draw-SportFace (Join-Path $sport "rpm_face_$($s.Id).png") 320 $s.Max $s.Major 0 $s.Mid $s.Minor 'x1000 r/min' 0.05 0.64 @{ Rect = @(138, 236, 44, 40); Fill = (Color 14 15 18) } -1 'rpm'
    Draw-SportFace (Join-Path $sport "rpm_red_ticks_$($s.Id).png") 320 $s.Max $s.Major 0 $s.Mid $s.Minor '' 0.05 0.64 $null -1 'rpm' 'ticks'
    Draw-SportFace (Join-Path $sport "rpm_red_numbers_$($s.Id).png") 320 $s.Max $s.Major 0 $s.Mid $s.Minor '' 0.05 0.64 $null -1 'rpm' 'numbers'
}
Draw-SportNeedle (Join-Path $sport 'needle.png') 14 180 34
Draw-SportNeedle (Join-Path $sport 'speed_needle.png') 10 113 21
Draw-SportHub (Join-Path $sport 'hub.png') 46
Draw-SportHub (Join-Path $sport 'speed_hub.png') 30
Draw-Atlas (Join-Path $sport 'digits_lcd.png') 17 33 'Segoe UI' (Color 28 36 14) 0.865
Draw-Atlas (Join-Path $sport 'digits_gear.png') 26 36 'Segoe UI' (Color 250 190 60)
$ini = @'
[skin]
name=Sport
author=Racing Master Mod
description=Two thin-rimmed dials with many ticks: a smaller speedometer on the left with a readout, and a big tachometer on the right with the gear. The tachometer scale follows the car's rev limit (0-9, 0-12, 0-15, 0-18 or 0-24 thousand rpm) and the speedometer scale the car's class (0-260, 0-300 or 0-360 km/h).
size=524x330
'@
foreach ($s in $sportSpeedScales) {
    $ini += Get-SpeedElements $s "speed_face_$($s.Id).png" '0,15' 'speed_needle.png' '5,92' '100,115'
}
$ini += @'
[element.speed_number]
type=digits
source=speed
atlas=digits_lcd.png
cell=17x33
at=74,153
digits=3
align=centre

[element.speed_hub]
type=image
picture=speed_hub.png
at=85,100
'@
foreach ($s in $sportScales) {
    $ini += Get-TachElements $s "rpm_face_$($s.Id).png" '204,5' 'needle.png' '7,146' '364,165' 152 5
}
$ini += @'
[element.rpm_hub]
type=image
picture=hub.png
at=341,142

[element.gear]
type=digits
source=gear
atlas=digits_gear.png
cell=26x36
at=351,243
'@
Set-Content -Path (Join-Path $sport 'skin.ini') -Value $ini -Encoding utf8

Write-Host "Sample skins written to $out"
