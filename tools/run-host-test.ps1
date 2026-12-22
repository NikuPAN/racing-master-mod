# Checks out\version.dll without the game. Nothing is shown on screen: every window the test
# programs create stays hidden.
#
# Every run of the mod gets its own LOCALAPPDATA folder under a temporary work folder, so the real
# %LOCALAPPDATA%\RacingMasterMod\mod.log (the evidence from a game run) is never touched.
#
# Runs, in order:
#   1. game layout, mod active     T1-T6: hook, Present1, PRESENT_TEST, ResizeBuffers, second chain, page protection
#   2. game layout, injected fault T7: the mod logs the fault, releases everything and switches itself off
#   3. old layout                  T8: 640x360 B8G8R8A8 SEQUENTIAL
#   4. test host, flag unset       dormant: no marker, no log folder
#   5. bystander, flag unset       T9: no user32/gdi32/d3d11/dxgi loaded, 17 of 17 forwards, no log folder
#   6. bystander, flag set         T10: a program not named testhost.exe stays dormant even with the flag
#   7. settings.ini UTF-8 + BOM    T13: stage=0 switches the mod off
#   8. settings.ini UTF-16         T13: stage=-1 and marker_seconds=ten are refused with a reason; old log archived
#   9. ini beside the DLL          racing-master-mod.ini overrides settings.ini
#  10. folder with a Chinese name  T14: the "loaded into" line is complete UTF-8
#  11. two hosts at once           T15: the second writes mod.<pid>.log
#  12. settings.ini UTF-16 BE      T13: stage=0 switches the mod off; the log starts with "loaded into"
#  13. ini without [mod], CR-only  keys before any heading count as [mod]; CR-only line endings split
#  14. ini under a wrong heading   the log says the file changed nothing and names [mod]
# Media remote (src\music\remote), against the silent fake player in testhost.exe media mode. Each run
# publishes the fake player for a few seconds; while it exists it is Windows' current media
# session (media keys and the Windows flyout point at it). No command can reach any other
# session: the mod refuses every app id but RACING_MASTER_MOD_TEST_MEDIA_APP in the test host.
# Every run's fake player has an app id of its own, so two runs can never command each other's.
#  15. basic       every command reaches the fake player in order and is confirmed; clean stop
#  16. ignore-pause the player accepts pause and keeps playing: "no effect"
#  17. no-repeat   the player offers no loop and no next: "not offered", nothing sent
#  18. vanish      the player closes its session on pause: "session gone", then waiting for it
#  19. late        the player appears 2 s after the mod: waiting, then ready without a restart
#  20. guard       commands may only go to another id: refused, nothing reaches the fake player
#  21. lifecycle   the game's Shutdown (sleep, wake), a media thread that stops answering, the
#                  freshness check, and rebuild mode (the fallback when change notices stop)
#  22. media, flag unset: the mod stays dormant, no log folder, nothing sent
#  22b. test player hidden     as in the game: a RacingMasterMod.TestHost. session is never listed,
#                  followed or commanded (RACING_MASTER_MOD_TEST_HIDE_TEST_PLAYERS=1)
#
# Music engine (src\music\engine):
#  23. musictest.exe               silent: decoding, playlist logic, gapless, persistence, picker.
#                                  One check per PASS/FAIL line it prints; SKIPPED lines are listed
#                                  with their reason and never count as passes.
#  24. ini with only [music]       the music engine's section is not reported as "changed nothing"
# Music panel (src\music\panel), with an example "Other app" inside the mod (no real media session is read
# or sent anything). Screenshots are copied to out\screens before the temporary folder is removed.
#  25. [panel] and [keys] values   good values accepted, bad ones refused with a reason, mod keeps running
#  26. [keys] chosen by the player the panel uses them; an unknown key name keeps the default and says why
#  27-32. screenshots              English and draft Chinese, small/medium/large text: bar, list,
#                                  settings row, "Other app" (24:25 of a 1:12:30 video); PNG files
#                                  with pixel checks; the bar at the bottom centre with the list and
#                                  settings row above it; no time cut off, times on the bar's line;
#                                  the bar holding still frame by frame as the list and settings
#                                  open; then each of the six places with the list and settings open,
#                                  the bar alone and the compact panel (flush, centred, sizes)
#  33-34. "Other app" variants     an app that allows only play and pause, and no app at all
#  34b. top centre from the ini    corner=top-center is read, the bar flush at the top centre
#                                  (each screenshot run also visits all six places, P1-P4)
#  35. panel and ResizeBuffers     five sizes with the panel, list and settings row drawing (large
#                                  text): the bar stays at the bottom centre, all of it on screen
#  36. fault inside the panel      game state put back, nothing leaked, mouse and keys back to the game
#  38. panel input                 clicks, pass-through, hotkeys, Insert, wheel, ClearInputMouse after
#                                  a gap, drop-down closing, text field, focus, "Other app", a drag
#                                  let go outside the game window, the compact panel (its buttons,
#                                  saved, Insert, the setting), heartbeat
# Integration of the panel, the music engine and the media remote:
#  39. [panel] mode=off            the loader alone: no panel, no music player, no other-app control
#  40. end to end, "My files"      songs from musictest.exe --fixtures (FLAC, MP3, tagged Opus and OGG
#                                  Vorbis); Insert, a click plays and the position advances, F7, F8,
#                                  F9, Add files through the picker (no window), focus pause, a
#                                  screenshot with the marker (kept in out\preview\integrated), a
#                                  close the game refuses (saved at once, music plays on), then a
#                                  real close after which the process ends at once (final save on disk)
#  41. end to end, "Other app"     the real media remote and the silent fake player: play, F8, F9,
#                                  F7 reach it and nothing else; screenshot in out\preview\integrated
#  42. settings.ini beside the DLL ignored, and the log says so once, with the two paths it reads
#  43-44. panel switched off       a fault in the window procedure, then a Dear ImGui assertion (both
#                                  at the first F12): the panel closes, the game gets every key and
#                                  click, and the worker pauses the song that was playing
#  45. two threads presenting      the same swap chain from two threads at once (as NVIDIA Smooth
#                                  Motion may): the mod draws only on the first, whose pipeline
#                                  state stays intact; the other is passed on and counted; the
#                                  frames move after the first is quiet for a second;
#                                  the present probe is off: nothing recorded, nothing logged
#  46. present probe on            the same with [debug] present_probe=1: the probe block's values
#                                  (threads, callers, tables, flags, Windows' present count), and
#                                  the Smooth Motion line pointed at a DLL the host loads; the
#                                  host's swap chain seen as it was made, and found to be Windows' own
#  47. a layer before the frames   the host is handed a stand-in layer's object instead of its swap
#                                  chain (as NVIDIA Smooth Motion does), and the layer's thread shows
#                                  every frame twice: the mod attaches to the layer, draws the panel
#                                  in the game's own frame on the game's thread (Y0-Y8) and passes the
#                                  layer's presents on untouched, taking no turns
#  49-52. meters through the panel   the pixel test skin from the demo drive, read back from the frame: needle
#                                  direction, bars, digits, place and size (100 % top left, 200 % bottom
#                                  right); a skin with mistakes is refused and draws nothing; demo off
#                                  draws nothing
#  53-54. the sample skin            skins\normal loads without a note and draws, with a typed rev limit (53) and with the demo's pretend one (54);
#                                  screenshots in out\screens
#  55. the game's memory             a stand-in game (the shapes of Unreal's name and object tables, the car's getters) holds a car; the mod's reader finds it and
#                                  the skin shows its numbers, checked pixel by pixel like run 49 (no demo, no typed rev limit)
#  56-56c. the meter window        display=window draws in a window of its own; with the panel off, and in the meters-only build
#                                  (out\hud), no hook of any kind is installed
#  56d-56e. hud with display=frame the meters-only build draws the skin into the host's own frame (its pipeline state unchanged),
#                                  also behind the stand-in for NVIDIA Smooth Motion's layer
#  56f. layer search             the stand-in on top of the mod's watch, as NVIDIA's is in the owner's game: the log-only search
#                                  finds it in memory
#  56g. d3d11 probe              the same with [debug] d3d11_probe=1: the log-only probe of Direct3D 11's context table sees the
#                                  stand-in's copy of the game's frame into the real swap chain's buffer, on the stand-in's thread
#  56h. frame list               the same with [debug] frame_list=1: every present the hook sees, with its times, in frames-*.csv
#  56i. wait for the drawing     the same with [debug] wait_for_draw_us=4000: after drawing, the frame waits for the graphics card
#                                  to finish the meters before it is passed on; the log counts the waits
#  56j. three buffers            the same with [debug] swap_chain_buffers=3: the stand-in's real swap chain, asked for with 2
#                                  buffers, is made with 3, and the meters are still drawn into the frames
#  48. meterstest.exe              silent: the meters mod's reading channel (a writer thread against a reader:
#                                  no torn reading) and demo drive; no window, no GPU
#
# Usage:  powershell -ExecutionPolicy Bypass -File tools\run-host-test.ps1 [-Scope all|meters]
# -Scope meters (the owner, 2026-12-03): only meterstest.exe and the meters runs (48-56c), for a commit that changes nothing outside
# src\meters, tools\testhost\meters and skins. The whole suite (the default) runs before any merge, push or release, and for every other commit.
# Exit code 0 = every check passed; 3 = not started because the game is running.

param([ValidateSet('all', 'meters')][string]$Scope = 'all')

$ErrorActionPreference = 'Stop'

# Never while the game runs. The media runs publish silent fake players, and Windows shares media
# sessions with every program on the PC: on 2026-11-15 the owner's in-game panel ("Other app")
# switched to the test's fake players while a suite ran. The mod now ignores them outside the test
# host as well, but the test is not run beside a game session at all. Only the process names are
# looked at; nothing is opened or read. RACING_MASTER_MOD_TEST_GAME_NAMES (comma-separated) replaces
# the names, so this refusal itself can be checked without the game.
$gameNames = @('g112-Win64-Shipping', 'g112')
if ($env:RACING_MASTER_MOD_TEST_GAME_NAMES) { $gameNames = @($env:RACING_MASTER_MOD_TEST_GAME_NAMES -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
$runningGame = @(Get-Process -Name $gameNames -ErrorAction SilentlyContinue)
if ($runningGame.Count) {
    $unique = @($runningGame | ForEach-Object { "$($_.Name).exe" } | Sort-Object -Unique)
    $verb = if ($unique.Count -gt 1) { 'are' } else { 'is' }
    Write-Host "The test was not started: $($unique -join ' and ') $verb running. The test publishes fake media players that every program on this PC can see, including the mod's panel inside the game. Close the game and run the test again."
    exit 3
}

$root = Split-Path -Parent $PSScriptRoot
$dll = Join-Path $root 'out\version.dll'
$hostExe = Join-Path $root 'out\testhost.exe'
$bystanderExe = Join-Path $root 'out\bystander.exe'
$musicTestExe = Join-Path $root 'out\musictest.exe'
$metersTestExe = Join-Path $root 'out\meterstest.exe'
foreach ($file in $dll, $hostExe, $bystanderExe, $musicTestExe, $metersTestExe) {
    if (-not (Test-Path $file)) {
        throw 'Build first: powershell -ExecutionPolicy Bypass -File build\build.ps1'
    }
}

$work = Join-Path ([IO.Path]::GetTempPath()) ("racing-master-mod-hosttest-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work | Out-Null
Copy-Item $dll, $hostExe, $bystanderExe $work

$realLocalAppData = $env:LOCALAPPDATA
$results = @()
$skipped = @()
$notes = @()   # facts about this PC that did not fail a check but should be read (see the summary)
$readManager = $null            # media session reading (Get-MediaSessionIds), set up on first use
$stuckPlayers = @()             # fake players from other runs that outlasted the wait (reported once)
$sessionsUnreadable = $false
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Record([string]$Name, [bool]$Ok) {
    $script:results += @{ Name = $Name; Ok = $Ok }
    Write-Host ("  => " + $(if ($Ok) { 'PASS' } else { 'FAIL' }) + "  $Name")
}

# Runs one program with LOCALAPPDATA pointed at its own folder and the given environment variables.
function Invoke-Run {
    # $Marker draws the test-only detection square the hook tests read (RACING_MASTER_MOD_TEST_MARKER).
    # On for direct runs (game/legacy/quick); the panel runs pass $false so screenshots stay clean,
    # and the few panel runs that need it set the env themselves.
    param([string]$Title, [string]$Exe, [string[]]$Arguments, [hashtable]$Environment, [string]$LogRoot, [bool]$Marker = $true)
    Write-Host ''
    Write-Host "--- $Title ---"
    New-Item -ItemType Directory -Force $LogRoot | Out-Null
    $env:LOCALAPPDATA = $LogRoot
    if ($Marker) { $env:RACING_MASTER_MOD_TEST_MARKER = '1' }
    foreach ($key in $Environment.Keys) { Set-Item -Path "Env:\$key" -Value $Environment[$key] }
    # Anything the program writes to its error stream is kept as a line, not turned into a script
    # error: under 'Stop', one such line would abort the whole test with no summary.
    $previousPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $lines = @(& $Exe @Arguments 2>&1 | ForEach-Object { "$_" })
        $exit = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previousPreference
        foreach ($key in $Environment.Keys) { Remove-Item -Path "Env:\$key" -ErrorAction SilentlyContinue }
        Remove-Item -Path 'Env:\RACING_MASTER_MOD_TEST_MARKER' -ErrorAction SilentlyContinue
        $env:LOCALAPPDATA = $realLocalAppData
    }
    $lines | ForEach-Object { Write-Host "    $_" }
    return @{ Exit = $exit; Lines = $lines; Log = (Join-Path $LogRoot 'RacingMasterMod\mod.log'); LogRoot = $LogRoot }
}

function Read-Log([string]$Path) {
    if (Test-Path $Path) { [IO.File]::ReadAllText($Path, [Text.Encoding]::UTF8) } else { '' }
}

function Write-Ini([string]$Path, [string[]]$Lines, [string]$Encoding) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $Path) | Out-Null
    $text = ($Lines -join "`r`n") + "`r`n"
    switch ($Encoding) {
        'utf8bom' { [IO.File]::WriteAllText($Path, $text, (New-Object System.Text.UTF8Encoding($true))) }
        'utf16'   { [IO.File]::WriteAllText($Path, $text, [Text.Encoding]::Unicode) }
        'utf16be' { [IO.File]::WriteAllText($Path, $text, [Text.Encoding]::BigEndianUnicode) }
        default   { [IO.File]::WriteAllText($Path, $text, $utf8) }
    }
}

$flag = @{ RACING_MASTER_MOD_TEST_HOST = '1' }

# A quiet sine tone as a 16-bit mono WAV file (our own content, generated each run). The
# frequency must divide the sample rate, so one period is a whole number of samples.
function New-ToneWav([string]$Path, [int]$Frequency, [int]$Seconds) {
    $rate = 22050
    $period = [int]($rate / $Frequency)
    $one = New-Object byte[] ($period * 2)
    for ($i = 0; $i -lt $period; $i++) {
        $value = [int][Math]::Round(0.25 * 32767 * [Math]::Sin(2 * [Math]::PI * $i / $period))
        [BitConverter]::GetBytes([int16]$value).CopyTo($one, $i * 2)
    }
    $periods = [int]($rate * $Seconds / $period)
    $dataBytes = $periods * $one.Length
    $stream = New-Object IO.MemoryStream
    $writer = New-Object IO.BinaryWriter($stream)
    $writer.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $writer.Write([int](36 + $dataBytes))
    $writer.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt ')); $writer.Write([int]16); $writer.Write([int16]1)
    $writer.Write([int16]1); $writer.Write([int]$rate); $writer.Write([int]($rate * 2)); $writer.Write([int16]2)
    $writer.Write([int16]16); $writer.Write([Text.Encoding]::ASCII.GetBytes('data')); $writer.Write([int]$dataBytes)
    for ($p = 0; $p -lt $periods; $p++) { $writer.Write($one) }
    $writer.Flush()
    [IO.File]::WriteAllBytes($Path, $stream.ToArray())
    $writer.Dispose()
}

# The songs every panel run finds in its music folder, which the real music engine scans at start.
# Neutral names in several scripts (Traditional Chinese, Japanese, Korean, a character outside the
# basic plane) and one long title, so the screenshots show how the panel draws them.
$songs = Join-Path $work 'songs'
New-Item -ItemType Directory -Force $songs | Out-Null
$songNames = @(
    @{ Name = '01 Alpha ' + [string][char]0x6E2C + [string][char]0x8A66 + '.wav'; Hz = 441 },
    @{ Name = '02 Beta ' + [string][char]0x30C6 + [string][char]0x30B9 + [string][char]0x30C8 + '.wav'; Hz = 630 },
    @{ Name = '03 Gamma ' + [string][char]0xD14C + [string][char]0xC2A4 + [string][char]0xD2B8 + '.wav'; Hz = 882 },
    @{ Name = '04 Delta ' + [char]::ConvertFromUtf32(0x2070E) + '.wav'; Hz = 490 },
    @{ Name = '05 A very long song title that keeps going well past the edge of the panel.wav'; Hz = 735 }
)
foreach ($song in $songNames) { New-ToneWav (Join-Path $songs $song.Name) $song.Hz 20 }
# The same songs plus a file named .wav whose content is not audio (64 fixed bytes), for the runs
# that draw the list (screenshots, resize): the engine marks it as unplayable and the panel must
# draw it in that state (the engine finds out on the first try to play it: the screenshot script
# clicks it before the list shot).
$songsWithUnplayable = Join-Path $work 'songs-with-unplayable'
New-Item -ItemType Directory -Force $songsWithUnplayable | Out-Null
Copy-Item (Join-Path $songs '*') $songsWithUnplayable
[IO.File]::WriteAllBytes((Join-Path $songsWithUnplayable '06 Cannot be played.wav'), [byte[]](1..64))

# One music panel run (testhost.exe panel ...). Nothing but the panel is on screen (no detection
# marker unless the run's own env asks for it); each run is also checked for a Dear ImGui assertion
# or reported mistake in its log.
function Invoke-PanelRun([string]$Title, [string]$Script, [string]$Name, [hashtable]$Environment, [string[]]$Ini, [string]$Songs = $songs, [bool]$AssertExpected = $false, [bool]$WindowWatched = $true) {
    $logRoot = Join-Path $work ('lad-panel-' + ($Title -replace '[^A-Za-z0-9]+', '-'))
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') $Ini 'utf8'
    New-Item -ItemType Directory -Force (Join-Path $logRoot 'RacingMasterMod\music') | Out-Null
    Copy-Item (Join-Path $Songs '*') (Join-Path $logRoot 'RacingMasterMod\music')
    $arguments = @('panel', $work, '10', $Script)
    if ($Name) { $arguments += $Name }
    $result = Invoke-Run $Title (Join-Path $work 'testhost.exe') $arguments ($flag + $Environment) $logRoot $false
    $text = Read-Log $result.Log
    Record "$($Title): host checks pass" ($result.Exit -eq 0)
    if ($AssertExpected) {
        # Only the deliberate assertion, logged once.
        Record "$($Title): only the deliberate Dear ImGui assertion in the log, once" (([regex]::Matches($text, 'IMGUI ASSERT')).Count -eq 1 -and $text.Contains('IMGUI ASSERT "test host: a deliberate assertion"') -and -not $text.Contains('reported a mistake'))
    } else {
        Record "$($Title): no Dear ImGui assertion or reported mistake in the log" (-not ($text -match 'IMGUI ASSERT|reported a mistake'))
    }
    if ($WindowWatched) {
        # The host closes its window with WM_CLOSE: the mod's window procedure tells the worker, and
        # waits after WM_DESTROY until the music is stopped and saved (at most half a second).
        Record "$($Title): when the game window closed, the music was stopped and saved before the window was gone" ($text.Contains('music: the game window is closing; stopping the music and saving the list') -and $text.Contains('music: stopped and saved') -and @($result.Lines -match 'music stopped and saved before the window was gone: yes$').Count -eq 1)
    } else {
        # No window procedure (minimal mode, mode=keys): the worker's window watch is the backstop.
        Record "$($Title): when the game window closed, the music was stopped and saved" ($text.Contains('music: the game window has closed; stopping the music and saving the list') -and $text.Contains('music: stopped and saved'))
    }
    # Frames drawn while the window still existed must not count as "frames still arrive".
    Record "$($Title): no ""frames still arrive"" line at an ordinary close" (-not $text.Contains('frames still arrive'))
    return @{ Exit = $result.Exit; Log = $text; Lines = $result.Lines }
}
$gameFirstFrame = 'first frame: 2558x1360, format 24, buffers 2, swap effect 4, windowed 1, samples 1'

try {
  if ($Scope -eq 'all') {
    # 1. Game layout, mod active. The product has no marker; Invoke-Run turns on the test-only
    # detection square (RACING_MASTER_MOD_TEST_MARKER) so the hook tests can read it.
    $run = Invoke-Run '1. game layout, mod active (T1-T6)' (Join-Path $work 'testhost.exe') @('game', $work, '8') $flag (Join-Path $work 'lad-active')
    $log = Read-Log $run.Log
    Record 'game layout: host checks T1-T6 pass' ($run.Exit -eq 0)
    Record 'game layout: log has the first-frame line the real game wrote' ($log.Contains($gameFirstFrame))
    Record 'version 0.4.0: in the DLL''s version resource and in the first log line' ([Diagnostics.FileVersionInfo]::GetVersionInfo($dll).FileVersion -eq '0.4.0' -and $log.Contains('Racing Master Mod 0.4.0 (') -and $log.Contains(' loaded into '))
    Record 'game layout: log says the hook attached to Present and Present1' ($log.Contains('attached to the frame presentation functions (Present and Present1)'))

    # 2. Injected fault.
    $run = Invoke-Run '2. game layout, injected fault at frame 300 (T7)' (Join-Path $work 'testhost.exe') @('game', $work, '8') ($flag + @{ RACING_MASTER_MOD_TEST_FAULT = '300' }) (Join-Path $work 'lad-fault')
    $log = Read-Log $run.Log
    Record 'fault: host alive, marker gone, ResizeBuffers succeeds' ($run.Exit -eq 0)
    Record 'fault: one log line names the exception and the module and says the mod switched itself off' ($log -match 'frame code failed \(exception 0x[0-9A-Fa-f]{8} at .+version\.dll\+0x[0-9a-f]+\) and has switched itself off')

    # 3. Old layout.
    $run = Invoke-Run '3. old layout (T8)' (Join-Path $work 'testhost.exe') @('legacy', $work, '8') $flag (Join-Path $work 'lad-legacy')
    Record 'old layout: marker found' ($run.Exit -eq 0)

    # 4. Test host without the flag: dormant.
    $run = Invoke-Run '4. test host, flag unset: mod must stay dormant' (Join-Path $work 'testhost.exe') @('quick', $work, '2') @{} (Join-Path $work 'lad-dormant')
    Record 'dormant host: forwarding works and the stand-in is in use' (($run.Lines -match '^forwarding: OK').Count -eq 1 -and ($run.Lines -match '^stand-in in use: yes').Count -eq 1)
    Record 'dormant host: no marker' (($run.Lines -match '^marker: not found').Count -eq 1)
    Record 'dormant host: no log folder created' (-not (Test-Path (Join-Path $run.LogRoot 'RacingMasterMod')))

    # 5. Bystander without the flag.
    $run = Invoke-Run '5. bystander, flag unset (T9)' (Join-Path $work 'bystander.exe') @() @{} (Join-Path $work 'lad-bystander')
    Record 'bystander: no extra DLL loaded, 17 of 17 forwards, stand-in in use' ($run.Exit -eq 0)
    Record 'bystander: no log folder created' (-not (Test-Path (Join-Path $run.LogRoot 'RacingMasterMod')))

    # 6. Bystander with the flag: the name check keeps it dormant.
    $run = Invoke-Run '6. bystander, flag set (T10)' (Join-Path $work 'bystander.exe') @() $flag (Join-Path $work 'lad-bystander-flag')
    Record 'bystander with flag: still dormant' ($run.Exit -eq 0 -and -not (Test-Path (Join-Path $run.LogRoot 'RacingMasterMod')))

    # 7. settings.ini saved as UTF-8 with a byte order mark, stage=0.
    $iniRoot = Join-Path $work 'lad-ini'
    Write-Ini (Join-Path $iniRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=0') 'utf8bom'
    $run = Invoke-Run '7. settings.ini with UTF-8 BOM, stage=0 (T13)' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $iniRoot
    $log = Read-Log $run.Log
    Record 'ini with BOM: stage 0 recognised, mod off' ($log.Contains('settings: stage 0') -and $log.Contains('stage 0: the mod is switched off') -and ($run.Lines -match '^marker: not found').Count -eq 1)

    # 8. settings.ini in UTF-16 with bad values; same folder, so the earlier log gets archived.
    Write-Ini (Join-Path $iniRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=-1') 'utf16'
    $run = Invoke-Run '8. settings.ini in UTF-16, stage=-1 (T13)' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $iniRoot
    $log = Read-Log $run.Log
    Record 'bad ini: stage=-1 refused with a reason, mod off' ($log.Contains('"stage=-1" is not 0 or 1') -and ($run.Lines -match '^marker: not found').Count -eq 1)
    $archived = @(Get-ChildItem (Join-Path $iniRoot 'RacingMasterMod') -Filter 'mod.*.log' | Where-Object { $_.Name -match '^mod\.\d{8}-\d{6}\.log$' })
    Record 'log of the previous run archived under a dated name' ($archived.Count -eq 1)

    # 9. The ini beside the DLL overrides settings.ini.
    $overrideDir = Join-Path $work 'override'
    New-Item -ItemType Directory -Force $overrideDir | Out-Null
    Copy-Item $dll, $hostExe $overrideDir
    $overrideRoot = Join-Path $work 'lad-override'
    Write-Ini (Join-Path $overrideRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=0') 'utf8'
    Write-Ini (Join-Path $overrideDir 'racing-master-mod.ini') @('[mod]', 'stage = 2 ; beside the DLL') 'utf8'
    $run = Invoke-Run '9. racing-master-mod.ini beside the DLL overrides settings.ini' (Join-Path $overrideDir 'testhost.exe') @('quick', $work, '1') $flag $overrideRoot
    $log = Read-Log $run.Log
    Record 'ini beside the DLL wins: its stage=2 (read as on) overrides settings.ini stage=0, so the mod runs' ($log.Contains('settings: stage 1') -and -not $log.Contains('stage 0: the mod is switched off') -and ($run.Lines -match '^marker: found').Count -eq 1)

    # 10. Folder whose name has Chinese characters (U+904A U+6232).
    $cjkDir = Join-Path $work ([string][char]0x904A + [string][char]0x6232)
    New-Item -ItemType Directory -Force $cjkDir | Out-Null
    Copy-Item $dll, $hostExe $cjkDir
    $run = Invoke-Run '10. folder with a Chinese name (T14)' (Join-Path $cjkDir 'testhost.exe') @('quick', $work, '1') $flag (Join-Path $work 'lad-cjk')
    $log = Read-Log $run.Log
    Record 'Chinese folder: the "loaded into" line carries the full path' ($log.Contains('loaded into ' + (Join-Path $cjkDir 'testhost.exe') + ' '))

    # 11. Two hosts at once share one log folder.
    $twoRoot = Join-Path $work 'lad-two'
    New-Item -ItemType Directory -Force $twoRoot | Out-Null
    Write-Host ''
    Write-Host '--- 11. two hosts at once (T15) ---'
    $env:LOCALAPPDATA = $twoRoot
    $env:RACING_MASTER_MOD_TEST_HOST = '1'
    try {
        $first = Start-Process -FilePath (Join-Path $work 'testhost.exe') -ArgumentList 'quick', "`"$work`"", '3' -NoNewWindow -PassThru
        Start-Sleep -Milliseconds 700
        & (Join-Path $work 'testhost.exe') quick $work 2 | ForEach-Object { Write-Host "    $_" }
        $first.WaitForExit()
    } finally {
        Remove-Item Env:\RACING_MASTER_MOD_TEST_HOST -ErrorAction SilentlyContinue
        $env:LOCALAPPDATA = $realLocalAppData
    }
    $pidLogs = @(Get-ChildItem (Join-Path $twoRoot 'RacingMasterMod') -Filter 'mod.*.log' | Where-Object { $_.Name -match '^mod\.\d+\.log$' })
    Record 'two hosts: mod.log and one mod.<pid>.log' ((Test-Path (Join-Path $twoRoot 'RacingMasterMod\mod.log')) -and $pidLogs.Count -eq 1)
    Record 'two hosts: the process-id log has content' ($pidLogs.Count -eq 1 -and (Read-Log $pidLogs[0].FullName).Contains('loaded into'))

    # 12. settings.ini saved as UTF-16 big endian (Notepad's "UTF-16 BE"), stage=0.
    $beRoot = Join-Path $work 'lad-ini-be'
    Write-Ini (Join-Path $beRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=0') 'utf16be'
    $run = Invoke-Run '12. settings.ini in UTF-16 big endian, stage=0 (T13)' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $beRoot
    $log = Read-Log $run.Log
    Record 'ini in UTF-16 big endian: stage 0 recognised, mod off' ($log.Contains('settings: stage 0') -and ($run.Lines -match '^marker: not found').Count -eq 1)
    Record 'log starts with the "loaded into" line' (($log -split "`r`n")[0] -match '^\[[^\]]+\] Racing Master Mod .* loaded into ')

    # 13. No [mod] heading and CR-only line endings: the keys still count as [mod].
    $crRoot = Join-Path $work 'lad-ini-cr'
    New-Item -ItemType Directory -Force (Join-Path $crRoot 'RacingMasterMod') | Out-Null
    [IO.File]::WriteAllText((Join-Path $crRoot 'RacingMasterMod\settings.ini'), "stage=0`r", $utf8)
    $run = Invoke-Run '13. settings.ini without a [mod] heading, CR-only line endings' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $crRoot
    $log = Read-Log $run.Log
    Record 'ini without heading, CR-only: stage 0 applied, mod off' ($log.Contains('settings: stage 0') -and $log.Contains('stage 0: the mod is switched off') -and ($run.Lines -match '^marker: not found').Count -eq 1)

    # 14. Every line under a heading that is not [mod]: the log must say the file changed nothing.
    $otherRoot = Join-Path $work 'lad-ini-other'
    Write-Ini (Join-Path $otherRoot 'RacingMasterMod\settings.ini') @('[other]', 'stage=0') 'utf8'
    $run = Invoke-Run '14. settings.ini whose only heading is not [mod]' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $otherRoot
    $log = Read-Log $run.Log
    Record 'ini under a wrong heading: log says the file changed nothing and names [mod]' ($log.Contains('changed nothing, because none of its lines is a key=value line under a [mod] heading'))

    # --- media remote ---------------------------------------------------------------------------------
    # Every run's fake player gets an app id of its own (this prefix plus a fresh suffix), and the
    # mod is told to command only that id. Windows tells sessions apart by app id alone: with one
    # fixed id for every run, a fake player published by another test run on this PC at the same
    # time took this run's commands (reproduced: 14 checks failed, the other process received
    # every command). See docs/agent-notes/test-host.md.
    $fakePrefix = 'RacingMasterMod.TestHost.FakePlayer'
    function New-FakeId { $fakePrefix + '.' + [Guid]::NewGuid().ToString('N').Substring(0, 12) }
    # The app ids in Windows' media session list, read only: no title is read and nothing is sent.
    # Returns @{ Ok; Ids } (Ok is false when Windows' media session API cannot be reached from here).
    function Get-MediaSessionIds {
        try {
            if (-not $script:readManager) {
                Add-Type -AssemblyName System.Runtime.WindowsRuntime
                $managerType = [Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager, Windows.Media.Control, ContentType = WindowsRuntime]
                $asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
                    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
                $script:readManager = $asTask.MakeGenericMethod($managerType)
            }
            $task = $script:readManager.Invoke($null, @([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager]::RequestAsync()))
            if (-not $task.Wait(3000)) { return @{ Ok = $false; Ids = @() } }
            return @{ Ok = $true; Ids = @($task.Result.GetSessions() | ForEach-Object { $_.SourceAppUserModelId }) }
        } catch {
            return @{ Ok = $false; Ids = @() }
        }
    }
    # Before a run publishes its fake player: wait (at most 10 s) until no fake player from an
    # earlier run is listed. One that stays is reported in plain words and in the summary, once,
    # and not waited for again; the run still goes ahead, because its own player has an id of its
    # own and cannot be confused with it. Sessions of other apps (a browser, a music player) are
    # ignored and never sent anything.
    function Wait-NoOtherFakePlayers([string]$Title) {
        $deadline = [DateTime]::Now.AddSeconds(10)
        do {
            $list = Get-MediaSessionIds
            if (-not $list.Ok) {
                if (-not $script:sessionsUnreadable) {
                    $script:sessionsUnreadable = $true
                    $script:notes += "${Title}: Windows' media session list could not be read from PowerShell, so the script did not check for fake players left by other runs"
                }
                return
            }
            $left = @($list.Ids | Where-Object { $_ -like "$fakePrefix*" -and $script:stuckPlayers -notcontains $_ })
            if ($left.Count -eq 0) { return }
            Start-Sleep -Milliseconds 200
        } while ([DateTime]::Now -lt $deadline)
        $script:stuckPlayers += $left
        $note = "${Title}: Windows still listed a fake test player from another run after 10 s ($($left -join ', ')). Most likely another test run is going on on this PC; only one should run at a time. This run went ahead: its own fake player has an id of its own, so neither run can command the other's player. Later runs do not wait for it again."
        Write-Host "    $note"
        $script:notes += $note
    }
    # Runs one media scenario. The mod's script sets what is sent; the scenario sets how the fake
    # player behaves. Returns the run plus what the fake player received and the id it used.
    function Invoke-Media([string]$Title, [string]$Scenario, [string]$Script, [string]$Folder, [hashtable]$Extra = @{}, [bool]$WithFlag = $true, [int]$Seconds = 40, [string]$FakeId = '') {
        if (-not $FakeId) { $FakeId = New-FakeId }
        $environment = @{ RACING_MASTER_MOD_TEST_FAKE_PLAYER_ID = $FakeId; RACING_MASTER_MOD_TEST_MEDIA_APP = $FakeId; RACING_MASTER_MOD_TEST_MEDIA_SCRIPT = $Script }
        if ($WithFlag) { $environment.RACING_MASTER_MOD_TEST_HOST = '1' }
        foreach ($key in $Extra.Keys) { $environment[$key] = $Extra[$key] }
        Wait-NoOtherFakePlayers $Title
        $run = Invoke-Run $Title (Join-Path $work 'testhost.exe') @('media', $work, "$Seconds", $Scenario) $environment (Join-Path $work $Folder)
        $received = ''
        foreach ($line in $run.Lines) { if ($line -match '^fake player received: (.*)$') { $received = $Matches[1] } }
        $run.Received = $received
        $run.Text = Read-Log $run.Log
        $run.Id = $FakeId
        return $run
    }
    # Every command line in the log names this run's fake player; titles never reach the log.
    function Test-MediaSafety($Run, [string]$Name) {
        $foreign = [regex]::Matches($Run.Text, '" (sent|not sent) to (?!' + [regex]::Escape($Run.Id) + '[: ])\S+')
        Record "${Name}: no command went to any app but the fake player" ($foreign.Count -eq 0)
        Record "${Name}: no track title in the log" (-not $Run.Text.Contains('Test track'))
    }
    function Test-CleanStop($Run, [string]$Name) {
        Record "${Name}: quit stopped the media thread cleanly and in time" ($Run.Text.Contains('music apps: stopped cleanly') -and $Run.Text -match 'the media thread returned in time')
    }

    # 15. Everything applied.
    $run = Invoke-Media '15. media remote: basic' 'basic' 'play;pause;toggle;next;previous;repeat-all;repeat-one;repeat-off;stop;quit' 'lad-media-basic'
    Record 'media basic: fake player published and the script finished' ($run.Exit -eq 0)
    Record 'media basic: the fake player published under this run''s own app id' (@($run.Lines -eq "fake player: app id $($run.Id)").Count -eq 1)
    Record 'media basic: the fake player received every command in order' ($run.Received -eq 'play, pause, play, next, previous, loop all, loop one, loop off, stop')
    Record 'media basic: all nine steps done' (([regex]::Matches($run.Text, 'step \d+ "[a-z-]+": done; state: ready')).Count -eq 9)
    Test-CleanStop $run 'media basic'
    Test-MediaSafety $run 'media basic'

    # 16. The player ignores pause.
    $run = Invoke-Media '16. media remote: player ignores pause' 'ignore-pause' 'play;pause;quit' 'lad-media-ignore'
    Record 'media ignore-pause: play done, pause "no effect"' ($run.Exit -eq 0 -and $run.Text.Contains('step 1 "play": done') -and $run.Text.Contains('step 2 "pause": no effect') -and $run.Received -eq 'play, pause')
    Record 'media ignore-pause: the message says the app did not respond and what to do' ($run.Text.Contains("$($run.Id) did not respond. Try again, or use $($run.Id) itself."))
    Test-MediaSafety $run 'media ignore-pause'

    # 17. The player offers neither loop nor next.
    $run = Invoke-Media '17. media remote: no loop, no next' 'no-repeat' 'repeat-all;next;read;quit' 'lad-media-norepeat'
    Record 'media no-repeat: the snapshot offers neither loop nor next and reports no loop' ($run.Text.Contains('step 3 "read": state: ready; app: "' + $run.Id + '"; status: paused; offers: play stop previous; loop: not reported; timeline: no; title shared: yes'))
    Record 'media no-repeat: both "not offered" and nothing sent' ($run.Exit -eq 0 -and $run.Text.Contains('step 1 "repeat-all": not offered') -and $run.Text.Contains('step 2 "next": not offered') -and $run.Received -eq 'nothing')
    Record 'media no-repeat: the messages name the reason' ($run.Text.Contains("$($run.Id) does not let other programs change looping. Change it in $($run.Id) itself.") -and $run.Text.Contains($run.Id + ' does not offer "next track" right now.'))

    # 18. The player closes its session while a command is in flight.
    $run = Invoke-Media '18. media remote: player vanishes' 'vanish' 'play;pause;play;quit' 'lad-media-vanish'
    Record 'media vanish: "session gone", then waiting for the app, nothing re-sent' ($run.Exit -eq 0 -and $run.Text.Contains('step 2 "pause": session gone; state: waiting for the app') -and $run.Text.Contains('step 3 "play": no session; state: waiting for the app') -and $run.Received -eq 'play, pause')
    Record 'media vanish: the message says the picked app closed and what to do' ($run.Text.Contains("$($run.Id) has closed. Start it again, or pick another app below."))
    Test-CleanStop $run 'media vanish'

    # 19. The player appears after the mod started.
    $run = Invoke-Media '19. media remote: player appears late' 'late' 'play;read;quit' 'lad-media-late'
    Record 'media late: the snapshot reads the player (playing, its controls, loop off, a title, no timeline)' ($run.Text.Contains('step 2 "read": state: ready; app: "' + $run.Id + '"; status: playing; offers: pause stop next previous loop; loop: off; timeline: no; title shared: yes'))
    Record 'media late: waiting for the app, then ready and play done' ($run.Exit -eq 0 -and $run.Text.Contains('the pick took effect; state: waiting for the app') -and $run.Text.Contains('the test player is ready after') -and $run.Text.Contains('step 1 "play": done') -and $run.Received -eq 'play')

    # 20. The guard: commands may only go to an id that is not the fake player.
    $guardId = New-FakeId
    $run = Invoke-Media '20. media remote: test guard' 'guard' 'play;next;quit' 'lad-media-guard' @{ RACING_MASTER_MOD_TEST_MEDIA_PICK = $guardId; RACING_MASTER_MOD_TEST_MEDIA_APP = 'RacingMasterMod.TestHost.NotThisOne' } -FakeId $guardId
    Record 'media guard: both commands refused, the fake player received nothing' ($run.Exit -eq 0 -and ([regex]::Matches($run.Text, 'refused to send')).Count -eq 2 -and $run.Received -eq 'nothing')

    # 21. The game's Shutdown (sleep and wake) and a media thread that stops answering.
    $run = Invoke-Media '21. media remote: sleep, wake, not answering, rebuild mode' 'lifecycle' 'play;sleep;wake;pause;hang;rebuild;play;repeat-all;pause;next;quit' 'lad-media-lifecycle'
    Record 'media lifecycle: sleep lets go but keeps the thread' ($run.Exit -eq 0 -and $run.Text.Contains('step 2 "sleep": state: off; the media thread is still running'))
    Record 'media lifecycle: wake controls the picked app again' ($run.Text -match 'step 3 "wake": state: ready' -and $run.Text.Contains('step 4 "pause": done'))
    Record 'media lifecycle: a stuck media thread shows as "not answering" and recovers' ($run.Text -match 'step 5 "hang": the snapshot said Windows is not answering after \d+ ms; ready again afterwards')
    Record 'media lifecycle: the freshness check ran and agreed' ($run.Text.Contains('music apps: a fresh check agrees with the held session'))
    Record 'media lifecycle: rebuild mode sends and confirms through a fresh manager' (([regex]::Matches($run.Text, 'step (7|8|9|10) "[a-z-]+": done')).Count -eq 4 -and $run.Received -eq 'play, pause, play, loop all, pause, next')
    Test-CleanStop $run 'media lifecycle'
    Test-MediaSafety $run 'media lifecycle'

    # 22. Without the test flag the mod stays dormant: no media code runs, nothing is sent.
    $run = Invoke-Media '22. media mode, flag unset: mod must stay dormant' 'basic' 'play;pause;quit' 'lad-media-dormant' @{} $false 4
    Record 'media dormant: the fake player was published, no log folder, nothing received' ((@($run.Lines -match '^fake player published at start: yes').Count -eq 1) -and -not (Test-Path (Join-Path $run.LogRoot 'RacingMasterMod')) -and $run.Received -eq 'nothing')

    # 22b. The game's view of a test player: outside the test host the mod never lists, follows or
    # commands a session whose app id starts with RacingMasterMod.TestHost. (on 2026-11-15 the
    # owner's panel switched to a suite's fake players). RACING_MASTER_MOD_TEST_HIDE_TEST_PLAYERS=1
    # gives the test host that behaviour; the script still picks the fake player and tries to play.
    $run = Invoke-Media '22b. media remote: the test player hidden as in the game' 'basic' 'play;read;quit' 'lad-media-hidden' @{ RACING_MASTER_MOD_TEST_HIDE_TEST_PLAYERS = '1' } $true 30
    $appsLine = [regex]::Match($run.Text, 'music apps: Windows answered in \d+ ms; [^\r\n]*').Value
    Record 'media hidden: the log says once that the test player is ignored, and it is not among the apps found' ($run.Exit -eq 0 -and ([regex]::Matches($run.Text, 'music apps: ignoring ' + [regex]::Escape($run.Id) + ', a silent player of the mod''s own developer test')).Count -eq 1 -and $appsLine -and -not $appsLine.Contains($run.Id))
    Record 'media hidden: the picked test player never appears, play finds no app, nothing reaches it' ($run.Text.Contains('the test player did not appear') -and $run.Text -match 'step 1 "play": no session' -and $run.Text.Contains('step 2 "read": state: waiting for the app;') -and $run.Received -eq 'nothing')

  }

    # --- meters --------------------------------------------------------------------------------------
    # 48. The meters mod's own test program: the lock-free reading channel and the demo drive. No window,
    # no GPU, no game; it links the same objects as version.dll.
    $run = Invoke-Run '48. meterstest.exe: the meters mod, silent' $metersTestExe @() @{} (Join-Path $work 'lad-meters')
    foreach ($line in $run.Lines) {
        if ($line -match '^PASS (.+)$') { Record "meters: $($Matches[1])" $true }
        elseif ($line -match '^FAIL (.+)$') { Record "meters: $($Matches[1])" $false }
    }
    Record 'meters: the test program ran to the end and reported its total, nothing failed' (@($run.Lines -match '^meterstest: \d+ passed, 0 failed').Count -eq 1 -and $run.Exit -eq 0)

  if ($Scope -eq 'all') {
    # --- music engine ---------------------------------------------------------------------------------
    # 23. The engine's own test program: no sound device (manual and null output only), no window,
    # the file dialog configured but never shown. It links the same objects as version.dll.
    $run = Invoke-Run '23. musictest.exe: the music engine, silent' $musicTestExe @((Join-Path $work 'music'), $root) @{} (Join-Path $work 'lad-music')
    foreach ($line in $run.Lines) {
        if ($line -match '^PASS (.+)$') { Record "music: $($Matches[1])" $true }
        elseif ($line -match '^FAIL (.+)$') { Record "music: $($Matches[1])" $false }
        elseif ($line -match '^SKIPPED (.+)$') { $skipped += "music: $($Matches[1])" }
    }
    # The total line proves the program ran to its end (a crash part-way would leave cases unseen).
    Record 'music: the test program ran to the end and reported its total' (@($run.Lines -match '^musictest: \d+ passed').Count -eq 1)
    $log = Read-Log $run.Log
    Record 'music log: tracks start, end and the list finishes, in plain lines' ($log.Contains('music: started ') -and $log.Contains('music: ended ') -and $log.Contains('music: list finished'))
    Record 'music log: a missing file is skipped with its reason' ($log -match 'music: skipped .+ \(file not found\)')
    Record 'music log: the watchdog restarted the output after the device loss' ($log.Contains('restarting the output device'))
    Record 'music log: Chinese file names are written in full (UTF-8)' ($log.Contains('music: started A ' + [string][char]0x6E2C + [string][char]0x8A66 + ' 440.wav'))
    Record 'music log: a settings.ini the engine cannot read is left as it is, and the log says why' ($log.Contains('music: settings.ini is there but could not be read just now (Windows error 223: larger than 1 MB), so it was left as it is'))
    Record 'music: no real audio device was opened (manual and null output only)' ($log.Contains('music: output opened (manual') -and -not $log.Contains('output opened (shared mode'))

    # 24. Only a [music] section (what the music engine writes when the player has no settings
    # file yet): the loader must not report that the file "changed nothing".
    $musicIniRoot = Join-Path $work 'lad-ini-music'
    Write-Ini (Join-Path $musicIniRoot 'RacingMasterMod\settings.ini') @('[music]', 'volume=60', 'loop=all') 'utf8'
    $run = Invoke-Run '24. settings.ini with only a [music] section' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $musicIniRoot
    $log = Read-Log $run.Log
    Record 'ini with only [music]: no "changed nothing" line, mod on' ($log.Contains('settings: read') -and -not $log.Contains('changed nothing') -and $log.Contains('hook: attached to the frame presentation functions'))

    # --- music panel ------------------------------------------------------------------------------
    # 25. [panel] and [keys]: good values are taken, bad ones refused with a reason; the mod runs on.
    $panelIniRoot = Join-Path $work 'lad-ini-panel'
    Write-Ini (Join-Path $panelIniRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=2', '[panel]', 'language=zh-TW', 'text_size=huge', 'mode=sometimes', 'source=other_app', 'colour=red', 'corner=middle', 'compact=2', '[keys]', 'next=F2', 'jump=F3', '[meters]', 'mode=maybe', 'shape=round', 'rev_limit=500') 'utf8'
    $run = Invoke-Run '25. settings.ini with [panel] and [keys] values' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $panelIniRoot
    $log = Read-Log $run.Log
    Record 'panel settings: bad values refused with a reason, unknown keys named, mod keeps running' ($log.Contains('"text_size=huge" is not small, medium or large') -and $log.Contains('"mode=sometimes" is not off, on or keys') -and $log.Contains('unknown key "colour" under [panel]') -and $log.Contains('"corner=middle" is not top-left, top-centre, top-right, bottom-left, bottom-centre or bottom-right') -and $log.Contains('"compact=2" is not 0 or 1') -and $log.Contains('unknown key "jump" under [keys]') -and $log.Contains('settings: stage 1') -and ($run.Lines -match '^marker: found').Count -eq 1)
    Record 'meters settings: a bad mode is refused with a reason, an unknown key is named, the meters stay off and say nothing' ($log.Contains('"mode=maybe" under [meters] is not off or on') -and $log.Contains('unknown key "shape" under [meters]') -and $log.Contains('"rev_limit=500" under [meters] is not the car''s rev limit in rpm, from 1000 to 40000') -and -not $log.Contains('meters: switched on'))

    # 27-32. Screenshots: English and the draft Chinese at each text size.
    foreach ($language in 'en', 'zh-TW') {
        foreach ($size in 'small', 'medium', 'large') {
            $prefix = "panel-$language-$size"
            # One of them also has a settings.ini over the 16 KB the panel reads (a long comment):
            # choosing "Other app" must leave that file alone rather than cut off its end.
            $extra = @()
            if ($language -eq 'en' -and $size -eq 'small') { $extra = @('; ' + ('x' * 17000), '[keys]', 'next=F8') }
            $panelRun = Invoke-PanelRun "panel screenshots, $language, $size text" 'shots' $prefix @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = $language; RACING_MASTER_MOD_TEXT_SIZE = $size; RACING_MASTER_MOD_TEST_REMOTE = 'full' } $extra $songsWithUnplayable
            Record "panel screenshots, $language, $size text: the engine said why the file could not be played" ($panelRun.Log.Contains('music: skipped 06 Cannot be played.wav (the file is damaged or is not what its name says)'))
            if ($extra.Count) {
                $bigIni = [IO.File]::ReadAllText((Join-Path $work 'lad-panel-panel-screenshots-en-small-text\RacingMasterMod\settings.ini'), [Text.Encoding]::UTF8)
                Record 'a settings.ini over 16 KB: the panel leaves it as it is (its end is kept) and the log says why' ($panelRun.Log.Contains('is larger than 16 KB, more than the panel reads; the file was left as it is') -and $bigIni.Contains('[keys]') -and $bigIni.Contains('next=F8') -and -not $bigIni.Contains('source=other_app'))
            }
        }
    }

    # 33-34. "Other app": an app that allows only play and pause and reports no timeline (the
    # screenshot runs above show one that allows everything, 24:25 into a 1:12:30 video), and no
    # app at all.
    Invoke-PanelRun 'panel, Other app allowing only play and pause' 'shot1' 'panel-en-medium-other-app-limited' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_SOURCE = 'other_app'; RACING_MASTER_MOD_TEST_REMOTE = 'limited' } @() | Out-Null
    Invoke-PanelRun 'panel, Other app with nothing playing' 'shot1' 'panel-zh-TW-medium-other-app-none' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'zh-TW'; RACING_MASTER_MOD_SOURCE = 'other_app'; RACING_MASTER_MOD_TEST_REMOTE = 'none' } @() | Out-Null

    # 34b. The sixth place, top centre, written the American way in settings.ini (0.3.2).
    $panelRun = Invoke-PanelRun 'panel, top centre from settings.ini' 'shot1' 'panel-en-medium-top-center-ini' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en' } @('[panel]', 'corner=top-center')
    Record 'corner=top-center in settings.ini: taken without a complaint, the bar flush at the top centre' (@($panelRun.Lines -eq 'panel corner: 5').Count -eq 1 -and -not $panelRun.Log.Contains('corner=top-center'))

    # 35. ResizeBuffers while the panel and its list are drawn.
    # The generated songs (Chinese, Japanese, Korean, CJK Extension B, a long title) and one file
    # that cannot be played.
    # Large text with the list and the settings row open: at the small sizes the list gives up rows
    # so that the whole panel stays on screen (R3).
    Invoke-PanelRun 'panel and ResizeBuffers' 'resize' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LIST = 'open'; RACING_MASTER_MOD_SETTINGS_ROW = 'open'; RACING_MASTER_MOD_TEXT_SIZE = 'large'; RACING_MASTER_MOD_LANG = 'en' } @() $songsWithUnplayable | Out-Null

    # 36. A fault inside the panel, between its two state swaps.
    $panelRun = Invoke-PanelRun 'panel fault' 'fault' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_TEST_PANEL_FAULT = '60' } @()
    Record 'panel fault: one log line names the exception and the module and says the mod switched itself off' ($panelRun.Log -match 'frame code failed \(exception 0x[0-9A-Fa-f]{8} at .+version\.dll\+0x[0-9a-f]+\) and has switched itself off')
    Record 'panel fault: the music is paused because nothing can control it any more, and the log says so' ($panelRun.Log.Contains('music: paused, because the panel that controls it has switched off with the rest of the mod'))

    # 36b. The same fault with the Smooth Motion stand-in: it comes while the panel holds
    # Direct3D's lock, which the fault handler must give back (host check F5: another thread can
    # still use the context; a leaked lock would freeze the game's render thread).
    $panelRun = Invoke-PanelRun 'panel fault while holding the lock' 'fault' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_TEST_PANEL_FAULT = '60'; RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL = 'd3d11.dll' } @()
    Record 'panel fault while holding the lock: the panel was taking turns when the fault came, and the fault was caught' ($panelRun.Log.Contains('the panel takes turns with the game while it draws') -and $panelRun.Log -match 'frame code failed \(exception 0x[0-9A-Fa-f]{8} at .+version\.dll\+0x[0-9a-f]+\)')

    # 37b. [panel] mode=keys (minimal mode): the panel is drawn, the keys are global hotkeys, and the
    # game window is never subclassed. The [keys] are F13-F19 so the test's real global hotkeys cannot
    # capture the owner's keys (no keyboard has F13-F19; shuffle's default F10 would be a real key). WindowWatched=$false: no window procedure.
    $panelRun = Invoke-PanelRun 'panel minimal mode' 'shot1' 'panel-en-minimal' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en' } @('[panel]', 'mode=keys', '[keys]', 'panel=F13', 'stop=F14', 'previous=F15', 'play_pause=F16', 'next=F17', 'loop=F18', 'shuffle=F19') $songs $false $false
    Record 'minimal mode: the panel is drawn, the game window is not subclassed, and the keys are global hotkeys' (($panelRun.Log -match 'panel: minimal mode \(\[panel\] mode=keys\): [1-7] of the keys work as global hotkeys') -and -not $panelRun.Log.Contains('watching the game window for clicks and keys'))

    # 26. Keys chosen in [keys]: taken by the panel; an unknown key name keeps the default and says why.
    $keysRoot = Join-Path $work 'lad-ini-keys'
    Write-Ini (Join-Path $keysRoot 'RacingMasterMod\settings.ini') @('[mod]', '[keys]', 'panel=none', 'next=Ctrl+F2', 'stop=Banana', 'media_keys=0') 'utf8'
    $run = Invoke-Run '26. settings.ini with keys chosen by the player' (Join-Path $work 'testhost.exe') @('quick', $work, '1') $flag $keysRoot
    $log = Read-Log $run.Log
    Record 'keys: the chosen keys are used, an unknown name keeps the default with a reason' ($log.Contains('panel: keys none panel, F5 stop, F6 previous, F7 play or pause, Ctrl+F2 next, F9 repeat, F10 shuffle; media keys off') -and $log.Contains('"stop=Banana" under [keys] is not a key name the mod knows; the default stays'))

    # 38. Input through the window procedure: clicks, pass-through, hotkeys, Insert and the rest.
    # Its settings.ini has a [panel] that ends in blank lines and a [keys] after it, so both writers'
    # section joins are checked at the end (one blank line between sections, CR LF, no BOM). The
    # line before [panel] and one inside it hold only spaces: they look blank and count as blank.
    $panelRun = Invoke-PanelRun 'panel input' 'input' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_TEXT_FIELD = '1' } @('  ', '[panel]', 'mode=on', '', "`t ", '[keys]', 'panel=Insert')
    Record 'panel input: the music engine and the other app were told what the keys and clicks asked for' ($panelRun.Log.Contains('test app: pause') -and -not $panelRun.Log.Contains('test app: next') -and -not $panelRun.Log.Contains('test app: stop') -and $panelRun.Log.Contains('music: started 02 Beta') -and $panelRun.Log.Contains('music: file dialog suppressed (test mode)') -and $panelRun.Log.Contains('panel: settings saved to'))
    Record 'panel input: the music engine played through the null device only (no sound card opened)' ($panelRun.Log.Contains('music: output opened (null') -and -not $panelRun.Log.Contains('output opened (shared mode'))
    # The panel ([panel] values) and the music engine ([music] section) both rewrite settings.ini
    # during this run; neither may undo the other's lines.
    $inputIni = [IO.File]::ReadAllText((Join-Path $work 'lad-panel-panel-input\RacingMasterMod\settings.ini'), [Text.Encoding]::UTF8)
    Record 'panel input: settings.ini keeps the panel''s and the music engine''s values side by side' ($inputIni.Contains('[panel]') -and $inputIni.Contains('language=en') -and $inputIni.Contains('source=my_files') -and $inputIni.Contains('[music]') -and $inputIni -match 'volume=\d+')
    $inputBytes = [IO.File]::ReadAllBytes((Join-Path $work 'lad-panel-panel-input\RacingMasterMod\settings.ini'))
    $joins = '^\[panel\]\r\nmode=on\r\nlanguage=en\r\ntext_size=\w+\r\npause_when_unfocused=\d\r\nsource=my_files\r\ncorner=bottom-centre\r\ncompact=0\r\n\r\n\[keys\]\r\npanel=Insert\r\n\r\n\[music\]\r\n(\w+=[^\r\n]*\r\n)+$'
    Record 'panel input: after both writers, one blank line between sections, the panel''s new keys right after its last line, CR LF only, no BOM' ($inputIni -match $joins -and -not ($inputIni -match '[^\r]\n|\r[^\n]') -and -not ($inputBytes.Length -ge 3 -and $inputBytes[0] -eq 0xEF -and $inputBytes[1] -eq 0xBB -and $inputBytes[2] -eq 0xBF))
    if (-not ($inputIni -match $joins)) { Write-Host "    settings.ini of the input run:"; Write-Host ($inputIni -replace "`r", '\r' -replace "`n", "\n`n") }
    Record 'panel input: the worker logged the music player start with the full path of the music folder' ($panelRun.Log.Contains('music: the player for your own songs has started; songs copied into ' + (Join-Path $work 'lad-panel-panel-input\RacingMasterMod\music') + ' are added at every start'))

    # --- integration ------------------------------------------------------------------------------
    # 39. [panel] mode=off: the loader alone, as in 0.2.0. Nothing of the music parts starts.
    $offRoot = Join-Path $work 'lad-ini-panel-off'
    Write-Ini (Join-Path $offRoot 'RacingMasterMod\settings.ini') @('[mod]', 'stage=2', '[panel]', 'mode=off', 'source=other_app', '[meters]', 'mode=on', 'skin=pixel') 'utf8'
    $run = Invoke-Run '39. [panel] mode=off: no panel, no music player, no other-app control' (Join-Path $work 'testhost.exe') @('quick', $work, '2') $flag $offRoot
    $log = Read-Log $run.Log
    Record 'mode=off: the loader still runs (hook attached, detection marker shown) and the log says why nothing of the music started' (($run.Lines -match '^marker: found').Count -eq 1 -and $log.Contains('panel: off ([panel] mode=off)') -and $log.Contains('music: neither your own songs nor other music apps are started, because the panel is off ([panel] mode=off)'))
    Record 'mode=off: the meters, switched on and drawn through the panel''s frame, say once that they need the panel and stay off' ($log.Contains('meters: switched on in settings, but display=frame draws the meters through the panel and [panel] mode is off, so they stay off') -and -not $log.Contains('meters: the skin'))
    Record 'mode=off: no music player, no other-app control, no window procedure, no music folder' (-not $log.Contains('the player for your own songs has started') -and -not $log.Contains('other app:') -and -not $log.Contains('music apps:') -and -not $log.Contains('watching the game window') -and -not (Test-Path (Join-Path $offRoot 'RacingMasterMod\music')))

    # 40. End to end, "My files": the panel driving the real music engine inside version.dll, with
    # songs made by the engine's own fixture writers, and the loader's marker on screen as well.
    $fixtures = Join-Path $work 'integrated-songs'
    $fx = Invoke-Run '40. musictest.exe --fixtures: songs for the end-to-end run' $musicTestExe @('--fixtures', $fixtures) @{} (Join-Path $work 'lad-fixtures')
    Record 'end to end: the songs were written (FLAC, MP3, tagged Opus and OGG Vorbis, a WAV to add)' ($fx.Exit -eq 0)
    $addFile = Join-Path $fixtures ('add\05 Epsilon ' + [string][char]0x6E2C + [string][char]0x8A66 + '.wav')
    # The host ends its process the moment its window is gone (RACING_MASTER_MOD_TEST_EXIT_AFTER_CLOSE),
    # as the game did on 2026-11-15: the final save must already be on disk by then.
    $panelRun = Invoke-PanelRun '40. end to end: the panel driving the music engine' 'integrated' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_PICKER_FILES = $addFile; RACING_MASTER_MOD_TEST_EXIT_AFTER_CLOSE = '1'; RACING_MASTER_MOD_TEST_MARKER = '1' } @() (Join-Path $fixtures 'music')
    $endIni = [IO.File]::ReadAllText((Join-Path $work 'lad-panel-40-end-to-end-the-panel-driving-the-music-engine\RacingMasterMod\settings.ini'), [Text.Encoding]::UTF8)
    $endPosition = if ($endIni -match 'position_ms=(\d+)') { [long]$Matches[1] } else { -1 }
    Record 'end to end: the process ended straight after the close, and the final save was on disk (the song and a place in it)' (@($panelRun.Lines -eq 'ending the process straight after the close').Count -eq 1 -and $endIni -match 'current=.+\.(flac|mp3|opus|ogg|wav)' -and $endPosition -gt 0)
    Record 'end to end: the close request was seen and the music was not stopped by it' ($panelRun.Log.Contains('music: the game was asked to close; the song and its place are saved now') -and $panelRun.Log.Contains('music: the game is still open 3 s after it was asked to close'))
    Record 'end to end: the engine inside version.dll played the MP3 and then the Opus song' ($panelRun.Log.Contains('music: started 02 Beta') -and $panelRun.Log.Contains('music: started 03 gamma.opus'))
    Record 'end to end: the picker handed over the chosen file from a window owned by the game window' ($panelRun.Log.Contains('music: file dialog suppressed (test mode); reporting 1 path(s) from RACING_MASTER_MOD_TEST_PICKER_FILES (owned by a top-level window)'))
    Record 'end to end: only the null device was opened (nothing audible)' ($panelRun.Log.Contains('music: output opened (null device') -and -not $panelRun.Log.Contains('output opened (shared mode'))
    # The host's window is never shown, so it is never minimised or in front, and has a title bar.
    Record 'end to end: the game window line names the picture size, windowed, behind another window' ($panelRun.Log -match 'game window: \d+x\d+, windowed, behind another window')

    # 40b. 0.3.2's additions: the engine's status line going by itself, and Clear list with its
    # question. No [mod] lines: no product marker.
    $panelRun = Invoke-PanelRun '40b. the passing status line and Clear list' 'extras' '' @{ RACING_MASTER_MOD_LANG = 'en' } @() (Join-Path $fixtures 'music')
    Record 'extras: the loader ran (stage 1) with no product marker' ($panelRun.Log.Contains('settings: stage 1') -and -not ($panelRun.Lines -match '^marker: found'))

    # 41. End to end, "Other app": the real media remote, started by the worker because "Other app"
    # was the last choice, controlling the host's silent fake player through Windows. For a few
    # seconds the fake player is Windows' current media session (see media-remote-tests.md).
    $otherId = New-FakeId
    Wait-NoOtherFakePlayers '41. end to end: Other app controlling the silent test player'
    $panelRun = Invoke-PanelRun '41. end to end: Other app controlling the silent test player' 'other-real' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_REMOTE = 'real'; RACING_MASTER_MOD_TEST_FAKE_PLAYER = '1'; RACING_MASTER_MOD_TEST_FAKE_PLAYER_ID = $otherId; RACING_MASTER_MOD_TEST_MEDIA_APP = $otherId } @('[panel]', 'source=other_app')
    $received = ''
    foreach ($line in $panelRun.Lines) { if ($line -match '^fake player received: (.*)$') { $received = $Matches[1] } }
    Record 'end to end other app: the worker started the control of other apps (last choice) and followed only the test player' ($panelRun.Log.Contains('other app: starting the control of other music apps') -and $panelRun.Log.Contains('other app: test host, so only the test player'))
    Record 'end to end other app: the fake player received play, next, loop one and pause, in that order' ($received -eq 'play, next, loop one, pause')
    Test-MediaSafety @{ Text = $panelRun.Log; Id = $otherId } 'end to end other app'

    # 42. A settings file under the per-user name, but next to the DLL (where the owner first put
    # it). Upper case on purpose. It holds stage=0, which would switch the mod off if it were read.
    $misplacedDir = Join-Path $work 'misplaced'
    New-Item -ItemType Directory -Force $misplacedDir | Out-Null
    Copy-Item $dll, $hostExe $misplacedDir
    Write-Ini (Join-Path $misplacedDir 'SETTINGS.INI') @('[mod]', 'stage=0') 'utf8'
    $misplacedRoot = Join-Path $work 'lad-misplaced'
    $run = Invoke-Run '42. settings.ini next to the DLL is ignored, with one plain log line' (Join-Path $misplacedDir 'testhost.exe') @('quick', $work, '1') $flag $misplacedRoot
    $log = Read-Log $run.Log
    $expected = 'settings: found ' + (Join-Path $misplacedDir 'settings.ini') + ' next to version.dll and ignored it; the mod reads ' + (Join-Path $misplacedDir 'racing-master-mod.ini') + ' or ' + (Join-Path $misplacedRoot 'RacingMasterMod\settings.ini') + ', so rename the file to racing-master-mod.ini or move it into that second folder'
    Record 'misplaced settings.ini: one line names it as ignored and gives the full paths of the two files the mod reads' (([regex]::Matches($log, [regex]::Escape($expected))).Count -eq 1)
    Record 'misplaced settings.ini: its stage=0 was not applied (the mod runs and hooks the frames)' ($log.Contains('hook: attached to the frame presentation functions') -and -not $log.Contains('stage 0: the mod is switched off'))
    Record 'no misplaced-file line when there is none (panel input run)' (-not (Read-Log (Join-Path $work 'lad-panel-panel-input\RacingMasterMod\mod.log')).Contains('next to version.dll and ignored it'))

    # 43-44. The panel switches itself off without a fault in the frame code (the marker and the
    # frame hook carry on): a fault in the mod's part of the window procedure, and a Dear ImGui
    # assertion. The panel closes and the worker pauses the song that was playing.
    $panelRun = Invoke-PanelRun '43. panel off after a fault in the window procedure' 'panel-off' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_TEST_PANEL_OFF = 'wndproc' } @()
    Record 'window procedure fault: the panel says it is closed for the session, the worker paused the music' ($panelRun.Log.Contains('the panel is closed for this session') -and $panelRun.Log.Contains('music: paused, because the music panel has switched itself off after an error'))
    Record 'window procedure fault: the frame code did not switch off (no fault line)' (-not $panelRun.Log.Contains('frame code failed'))
    $panelRun = Invoke-PanelRun '44. panel off after a Dear ImGui assertion' 'panel-off' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_TEST_PANEL_OFF = 'assert' } @() $songs $true
    Record 'ImGui assertion: the worker paused the music, once' (([regex]::Matches($panelRun.Log, 'music: paused, because')).Count -eq 1 -and $panelRun.Log.Contains('music: paused, because the music panel has switched itself off after an error'))

    # 45. Two threads presenting the same swap chain at once (NVIDIA Smooth Motion may do this in
    # the game): the mod draws only on the thread that presented first, whose pipeline state stays
    # intact; the other thread's presents pass straight on; the frames move to the other thread only
    # after the first was quiet for a second. No fault, no ImGui assertion.
    $panelRun = Invoke-PanelRun '45. presents from two threads at once' 'concurrent' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en' } @()
    Record 'two threads at once: the log names the second thread and the move, the 30 s line is not needed, nothing failed' ($panelRun.Log.Contains('the game''s frames also arrive from a second thread') -and $panelRun.Log.Contains('the game''s frames now come from another thread') -and -not $panelRun.Log.Contains('frames were shown from two threads at the same moment') -and -not $panelRun.Log.Contains('frame code failed'))
    Record 'present probe off (the default): no probe line, nothing recorded, no Smooth Motion line' (@($panelRun.Lines -eq 'probe calls recorded: 0').Count -eq 1 -and -not $panelRun.Log.Contains('present probe') -and -not $panelRun.Log.Contains('Smooth Motion is on'))

    # 46. The same with [debug] present_probe=1, a block every 2 s instead of 30, and the Smooth
    # Motion check pointed at a DLL the host does load (the real NvPresent64.dll is never here).
    # With Smooth Motion seen, the panel takes turns with the game on the drawing context (the
    # host's K6: its thread keeps drawing while the mod draws on the second thread).
    $panelRun = Invoke-PanelRun '46. present probe on, presents from two threads' 'concurrent' '' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_PROBE_SECONDS = '2'; RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL = 'd3d11.dll' } @('[debug]', 'present_probe=1')
    $probe = $panelRun.Log
    $recorded = 0
    foreach ($line in $panelRun.Lines) { if ($line -match '^probe calls recorded: (\d+)$') { $recorded = [long]$Matches[1] } }
    Record 'present probe on: the log says so, and presents were recorded' ($probe.Contains('present probe: on ([debug] present_probe=1)') -and $recorded -gt 0)
    Record 'present probe: two threads, both inside the hook at once at some point' ($probe -match 'at most [2-9] threads inside the hook at once; threads: \d+ x\d+ (\([^)]*\) )?\d+ x\d+.*\(2 in all\)')
    $mainThread = ''; $secondThread = ''
    foreach ($line in $panelRun.Lines) { if ($line -match '^thread ids: this (\d+), second (\d+)$') { $mainThread = $Matches[1]; $secondThread = $Matches[2] } }
    Record 'present probe: each thread''s line says what the frame work did with its presents (drawn on the first, passed on for the second)' ($mainThread -and $probe -match ('threads:.* ' + $mainThread + ' x\d+ \([^)]*panel drawn \d+') -and $probe -match ('threads:.* ' + $secondThread + ' x\d+ \([^)]*game frame from a thread the mod does not draw on \d+'))
    Record 'present probe: presents called from code in no module (the second thread''s) get their own line with outcomes' ($probe -match 'present probe: called from code in no module: Present \d+, Present1 \d+; .*game frame from a thread the mod does not draw on \d+')
    Record 'present probe: the caller is the host program, with the frame work''s outcomes' ($probe -match 'present probe: called from testhost\.exe: Present \d+, Present1 \d+; .*panel drawn \d+.*game frame from a thread the mod does not draw on \d+')
    Record 'present probe: the original Present is in dxgi.dll and the patched table entry points into the mod' ($probe -match '(?i)the Present the mod passes frames on to is in dxgi\.dll .*the patched table''s Present entry now points into version\.dll')
    Record 'present probe: the swap chain uses the patched table, whose Present entry is the mod''s' ($probe -match '(?i)present probe: swap chain [0-9a-f]+, \d+ presents: its function table is in dxgi\.dll \(the table the mod patched\), and its Present entry points into version\.dll')
    Record 'present probe: Windows'' own present count of the game''s swap chain is reported and moves' ($probe -match 'Windows counted [1-9]\d* presents of the game''s swap chain')
    Record 'present probe: flags and sync intervals are listed' ($probe -match 'present probe: flags: none \d+.*; sync interval: 0 x\d+')
    Record 'Smooth Motion check: one plain line when its DLL is loaded (here a stand-in name)' (([regex]::Matches($probe, 'NVIDIA Smooth Motion is on for this game')).Count -eq 1)
    Record 'Smooth Motion: the drawing is followed by a fence signal of the mod''s own (frame_draw.h, SetSignalAfterDraw; on by default)' ($probe.Contains('the panel takes turns with the game while it draws (Direct3D''s own lock') -and $probe.Contains('; a fence of the mod''s own is signalled after each drawing'))
    Record 'Smooth Motion: the panel says once that it takes turns with the game, and why it could not never comes up' (([regex]::Matches($probe, 'panel: NVIDIA Smooth Motion is on, so the panel takes turns with the game while it draws \(Direct3D''s own lock (was already on|was off and is now on)\)')).Count -eq 1 -and -not $probe.Contains('offers no lock'))
    # The mod notes every swap chain made after its start (creation_watch.h): the host's own, made
    # through the factory as the game makes its, is seen and found to be an ordinary one.
    Record 'watch: the making of the host''s swap chain was seen, and the object found to be Windows'' own' ($probe.Contains('watch: swap chains are watched as they are made') -and $probe -match 'watch: swap chain [0-9A-Fa-f]+ made for window [0-9A-Fa-f]+ \(class "[^"]+", not visible, \d+x\d+\) at the request of testhost\.exe \(thread \d+, CreateSwapChain, device [0-9A-Fa-f]+\): the object handed back is Windows'' own \(its function table is in dxgi\.dll\)')

    # 47. A driver's layer between the game and its frames, as NVIDIA Smooth Motion's is (the
    # host's stand-in, tools\testhost\fake_layer.h): the host is handed the layer's object instead
    # of its swap chain and presents to it, and the layer's own thread shows every frame twice
    # through the real swap chain. The mod sees the object being made, attaches to it, draws the
    # panel into the game's own frame on the game's thread, and passes the layer's presents on
    # untouched; Direct3D's lock stays off (no taking turns there).
    $gate = 'RacingMasterMod.TestHost.Gate.' + ([guid]::NewGuid().ToString('N').Substring(0, 12))
    $panelRun = Invoke-PanelRun '47. a layer between the game and its frames' 'layer' 'layer' @{ RACING_MASTER_MOD_PANEL = 'open'; RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_PROBE_SECONDS = '2'; RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL = 'd3d11.dll'; RACING_MASTER_MOD_TEST_LAYER = '1'; RACING_MASTER_MOD_TEST_CREATION_GATE = $gate } @('[debug]', 'present_probe=1')
    $layer = $panelRun.Log
    Record 'layer: the host''s stand-in was in place before the mod''s watch' (@($panelRun.Lines -eq "stand-in layer in DXGI's factory table: yes").Count -eq 1)
    Record 'layer: the object the game was handed is recognised as another program''s layer, and the mod attached to it' ($layer -match 'watch: swap chain [0-9A-Fa-f]+ made for window [0-9A-Fa-f]+ \(class "[^"]+", not visible, \d+x\d+\) at the request of testhost\.exe \(thread \d+, CreateSwapChain, device [0-9A-Fa-f]+\): the object handed back is another program''s layer \(its function table is in testhost\.exe\)' -and $layer.Contains('watch: the mod attached to that layer (testhost.exe)'))
    Record 'layer: the worker says once that the panel is drawn in the game''s own frames' (([regex]::Matches($layer, 'the game''s own frames reach the mod through another program''s layer')).Count -eq 1)
    $mainThread = ''
    foreach ($line in $panelRun.Lines) { if ($line -match '^thread ids: this (\d+)$') { $mainThread = $Matches[1] } }
    Record 'layer: the probe shows the panel drawn on the game''s thread and the layer''s presents passed on from another' ($mainThread -and $layer -match ('threads:.* ' + $mainThread + ' x\d+ \(panel drawn \d+[^)]*\)') -and $layer -match 'threads:.* \d+ x\d+ \(shown by the layer below with the panel already in it \d+\)')
    Record 'layer: the probe names the layer''s object as one the mod is attached to' ($layer -match '(?i)present probe: swap chain [0-9a-f]+, \d+ presents: its function table is in testhost\.exe \(another program''s layer, which the mod is attached to as well\), and its Present entry points into version\.dll')
    Record 'layer: the Smooth Motion line says the panel is in the game''s own frame, and the mod takes no turns' ($layer.Contains('The game hands its frames to NVIDIA''s layer and the mod draws the music panel into the game''s own frame') -and -not $layer.Contains('takes turns with the game while it draws') -and -not $layer.Contains('frame code failed'))

  }

    # --- meters through the panel's frame (runs 49-55) ----------------------------------------------------
    # The pixel test skin (tools\testhost\meters\test_skin.h, written by meterstest.exe --write-test-skin)
    # is drawn from the demo drive frozen at one moment; the host reads the frame back and checks the
    # needle's direction, the bars, the digits and the skin's place and size for exactly those numbers.
    function Write-TestSkin([string]$Title, [string]$Name, [string]$Kind) {
        $dir = Join-Path (Join-Path $work ('lad-panel-' + ($Title -replace '[^A-Za-z0-9]+', '-'))) "RacingMasterMod\skins\$Name"
        New-Item -ItemType Directory -Force (Split-Path -Parent $dir) | Out-Null
        & $metersTestExe '--write-test-skin' $dir $Kind | Out-Null
    }
    $title = '49. meters: the pixel test skin, 100 percent, top left'
    Write-TestSkin $title 'pixel' 'good'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_SCALE = '100'; RACING_MASTER_MOD_TEST_METERS_CORNER = 'top-left'; RACING_MASTER_MOD_TEST_METERS_MARGIN = '0' } @('[meters]', 'mode=on', 'skin=pixel', 'demo=1', 'corner=top-left', 'margin=0', 'scale=100', 'rev_limit=8000')
    $meterLog = $panelRun.Log
    Record 'meters: the skin loaded with its eight elements and seven pictures, and says nothing else about the file' ($meterLog.Contains('meters: the skin "Pixel test" loaded (8 elements, 7 pictures)') -and -not $meterLog.Contains('meters: problem:') -and -not $meterLog.Contains('meters: note:'))
    Record 'meters: the demo drive says it is on, and the first drawn frame is logged once' ($meterLog.Contains('meters: the demo drive is on: the skin shows a made-up drive, not the game''s numbers') -and ([regex]::Matches($meterLog, 'meters: the skin "Pixel test" is on screen \(100%, 8 elements\)')).Count -eq 1)
    Record 'meters: the demo drive''s tachometer in rpm says which rev limit its numbers use' ($meterLog.Contains('meters: the demo drive''s rpm numbers use the rev limit you gave, 8000 rpm'))
    Record 'meters: no fault in the frame code' (-not $meterLog.Contains('frame code failed'))

    $title = '50. meters: the pixel test skin, 200 percent, bottom right'
    Write-TestSkin $title 'pixel' 'good'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_DEMO_TIME = '3'; RACING_MASTER_MOD_TEST_METERS_SCALE = '200'; RACING_MASTER_MOD_TEST_METERS_CORNER = 'bottom-right'; RACING_MASTER_MOD_TEST_METERS_MARGIN = '10' } @('[meters]', 'mode=on', 'skin=pixel', 'demo=1', 'corner=bottom-right', 'margin=10', 'scale=200', 'rev_limit=8000')
    Record 'meters: at 200 percent the skin is drawn at that size and says so' ($panelRun.Log.Contains('meters: the skin "Pixel test" is on screen (200%, 8 elements)'))

    $title = '51. meters: a skin with mistakes is refused and nothing is drawn'
    Write-TestSkin $title 'broken' 'bad'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'nothing' } @('[meters]', 'mode=on', 'skin=broken', 'demo=1')
    $meterLog = $panelRun.Log
    Record 'meters: a broken skin.ini is refused with every mistake named, in file order, and the log says nothing is drawn' ($meterLog -match 'meters: problem: skin\.ini line 3: "size=big" is not a width and height' -and $meterLog -match 'meters: problem: skin\.ini line 6: "type=gauge" is not a kind of element' -and $meterLog -match 'meters: problem: skin\.ini line 8: \[element\.b\] is a dial and needs a needle picture' -and $meterLog.Contains('meters: the skin "broken" did not load, so nothing is drawn') -and -not $meterLog.Contains('is on screen'))

    $title = '52. meters: with the demo off the mod looks for the game''s memory, finds none in the host, and draws nothing'
    Write-TestSkin $title 'pixel' 'good'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'nothing' } @('[meters]', 'mode=on', 'skin=pixel', 'demo=0')
    Record 'meters: with the demo off the skin follows the game''s memory, the host has none, and the log says what was not found' ($panelRun.Log.Contains('meters: the skin follows the player''s car, read from the game''s memory (read only; nothing is written to the game)') -and $panelRun.Log.Contains('the name table was not found in the executable''s data') -and $panelRun.Log.Contains('the game''s memory could not be read yet; trying again every few seconds') -and $panelRun.Log.Contains('meters: the skin "Pixel test" loaded'))
    Record 'meters: a tachometer in rpm says it takes the car''s own rev limit, and what to write for a fallback' ($panelRun.Log.Contains('if that cannot be read it stays hidden. Under [meters] write rev_limit='))
    # 53. The sample skin in the repository (skins\normal) loads without a single note and draws; each screenshot (20 s into the demo drive) goes
    # to out\screens with the panel's. Its tachometer's ticks and numbers are made for the range the car gets (round the rev limit to the nearest 1000, add 1000; above 16000 the first stretch is squeezed):
    # 6500 gives a gauge to 8000, 7500 to 9000, exactly 9000 to 10000, 13000 to 14000, 17000 to 19000 (numbers every 2000) and 22000 to 23000.
    $sampleCases = @(
        @{ Skin = 'normal'; Limit = 6500;  Label = '53';  Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-6500' },
        @{ Skin = 'normal'; Limit = 7500;  Label = '53b'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-7500' },
        @{ Skin = 'normal'; Limit = 9000;  Label = '53c'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-9000' },
        @{ Skin = 'normal'; Limit = 13000; Label = '53d'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-13000' },
        @{ Skin = 'normal'; Limit = 17000; Label = '53e'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-17000' },
        @{ Skin = 'normal'; Limit = 22000; Label = '53f'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-22000' },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53g'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-9000' },
        @{ Skin = 'pro';    Limit = 17000; Label = '53h'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-17000' },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53i'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-psi'; Psi = $true },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53j'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-hidden'; Hidden = 'gbtp' },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53k'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-redline'; DemoRpm = '1.0' },
        @{ Skin = 'normal'; Limit = 9000;  Label = '53l'; Elements = '12 elements, 11 pictures'; Shot = 'meters-normal-redline'; DemoRpm = '1.0' },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53m'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-extra-off'; Twin = '0' },
        @{ Skin = 'pro';    Limit = 9000;  Label = '53n'; Elements = '28 elements, 22 pictures'; Shot = 'meters-pro-extra-on'; Twin = '1' })
    foreach ($case in $sampleCases) {
        $sample = $case.Skin
        $title = "$($case.Label). meters: the sample skin $sample with a rev limit of $($case.Limit)"
        $skinRoot = Join-Path (Join-Path $work ('lad-panel-' + ($title -replace '[^A-Za-z0-9]+', '-'))) 'RacingMasterMod\skins'
        New-Item -ItemType Directory -Force $skinRoot | Out-Null
        Copy-Item (Join-Path $root "skins\$sample") (Join-Path $skinRoot $sample) -Recurse
        $counts = $case.Elements
        $panelRun = Invoke-PanelRun $title 'meters' "$($case.Shot)-fast" @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'shot'; RACING_MASTER_MOD_TEST_METERS_SHOT = $case.Shot; RACING_MASTER_MOD_TEST_METERS_HIDDEN = [string]$case.Hidden; RACING_MASTER_MOD_TEST_DEMO_RPM = [string]$case.DemoRpm; RACING_MASTER_MOD_TEST_DEMO_BOOST2 = [string]$case.Twin } (@('[meters]', 'mode=on', "skin=$sample", 'demo=1', 'corner=top-left', 'margin=0', "rev_limit=$($case.Limit)") + @($case.Psi | Where-Object { $_ } | ForEach-Object { 'boost_unit=psi' }))
        $skinName = (Get-Culture).TextInfo.ToTitleCase($sample)
        Record "meters: the sample skin $sample loads ($counts) without a problem or a note, and is drawn ($($case.Limit) rpm)" ($panelRun.Log.Contains("meters: the skin `"$skinName`" loaded ($counts)") -and -not $panelRun.Log.Contains('meters: problem:') -and -not $panelRun.Log.Contains('meters: note:') -and $panelRun.Log.Contains("meters: the skin `"$skinName`" is on screen"))
        if (-not $panelRun.Log.Contains("meters: the skin `"$skinName`" loaded ($counts)") -or $panelRun.Log.Contains('meters: problem:') -or $panelRun.Log.Contains('meters: note:')) { ($panelRun.Log -split "`n" | Where-Object { $_ -match 'meters:' }) | ForEach-Object { Write-Host "      $_" } }
        Record "meters: the sample skin $sample uses the typed rev limit for its rpm numbers ($($case.Limit) rpm)" ($panelRun.Log.Contains("rev limit you gave, $($case.Limit) rpm"))
        if ($case.Hidden) {
            Record 'meters: the hotkeys'' groups can be hidden (G meter, boost gauge, tyres, power): each says so in the log' ($panelRun.Log.Contains('hotkey: the G meter hidden') -and $panelRun.Log.Contains('hotkey: the boost gauge hidden') -and $panelRun.Log.Contains('hotkey: the tyres hidden') -and $panelRun.Log.Contains('hotkey: the power and torque hidden'))
        }
    }

    # 53m/53n: the demo car with the A80's extra-output switch, off and on. The pro skin's power bar shows power_fill_extra.png (blue) only while it
    # is on (picture_extra=, the owner's choice of 2026-12-06): the "on" shot holds clearly more blue pixels than the "off" one (the cold tyres are blue in both).
    $blueCount = {
        param([string]$Path)
        if (-not (Test-Path $Path)) { return -1 }
        Add-Type -AssemblyName System.Drawing
        $bmp = [Drawing.Bitmap]::FromFile($Path)
        try {
            $n = 0
            for ($y = 0; $y -lt $bmp.Height; $y++) { for ($x = 0; $x -lt $bmp.Width; $x++) { $c = $bmp.GetPixel($x, $y); if ($c.B -gt 150 -and $c.B -gt $c.R + 80 -and $c.B -gt $c.G + 20) { $n++ } } }
            return $n
        } finally { $bmp.Dispose() }
    }
    $blueOff = & $blueCount (Join-Path $work 'screens\meters-pro-extra-off.png')
    $blueOn = & $blueCount (Join-Path $work 'screens\meters-pro-extra-on.png')
    Write-Host "    blue pixels: extra output off $blueOff, on $blueOn"
    Record 'meters: the pro skin''s power bar turns blue while the car''s extra output is on, and only then' ($blueOff -ge 0 -and $blueOn -gt $blueOff + 100)

    # 54. The same skin with no rev limit given: the demo drive pretends to be a car with 8500 rpm, says so, and the
    # screenshot shows what the tachometer looks like then.
    $title = '54. meters: the sample skin normal with the demo drive''s pretend rev limit'
    $skinRoot = Join-Path (Join-Path $work ('lad-panel-' + ($title -replace '[^A-Za-z0-9]+', '-'))) 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root "skins\normal") (Join-Path $skinRoot 'normal') -Recurse
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'shot'; RACING_MASTER_MOD_TEST_METERS_SHOT = 'meters-normal-pretend' } @('[meters]', 'mode=on', 'skin=normal', 'demo=1', 'corner=top-left', 'margin=0')
    Record 'meters: with no rev limit the demo drive pretends to be a car with 8500 rpm and says so' ($panelRun.Log.Contains('no rev limit is given, so the demo drive pretends to be a car with 8500 rpm') -and -not $panelRun.Log.Contains('meters: problem:') -and -not $panelRun.Log.Contains('meters: note:'))
    # 55. The game's memory. The host builds a stand-in game (tools\testhost\meters\fake_game.h: the shapes of Unreal's name and
    # object tables and of the game's car getters, with other offsets) holding the car the demo drive has at 20 s. The mod's
    # reader must find it, pick the player's car among two, and the skin must show those numbers: the same pixel checks as run
    # 49, but with no demo and no typed rev limit, so speed, rpm, rev limit and gear all come out of memory.
    $title = '55. meters: the skin follows a car read from the game''s memory (the host''s stand-in game)'
    Write-TestSkin $title 'pixel' 'good'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_FAKE_GAME = '1'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_SCALE = '100'; RACING_MASTER_MOD_TEST_METERS_CORNER = 'top-left'; RACING_MASTER_MOD_TEST_METERS_MARGIN = '0' } @('[meters]', 'mode=on', 'skin=pixel', 'demo=0', 'corner=top-left', 'margin=0', 'scale=100')
    $gameLog = $panelRun.Log
    foreach ($costLine in ($gameLog -split "`n" | Where-Object { $_ -match 'meters window cost|meters reading cost|looking for the car took' })) { Write-Host "    $costLine" }
    Record 'game memory: the name table, the object table and the object layout are found, and the car class is found through its functions' ($gameLog.Contains('the game''s memory: name table found') -and $gameLog.Contains('the game''s memory: object table found (6000 objects)') -and $gameLog.Contains('object layout confirmed (the super-class field of a class is at 0x40)') -and $gameLog.Contains('the car''s class is "FakeCar" (its functions point at the code found)'))
    Record 'game memory: each number''s place is read from the game''s own getter code, not remembered' ($gameLog.Contains('engine speed is at 0x1618 in the car''s state (pointer at 0x38 in the car object)') -and $gameLog.Contains('the rev limit is at 0x150C in the car''s state') -and $gameLog.Contains('speed is at 0x1888 in the car''s state') -and $gameLog.Contains('the gear is at 0x17B0 in the car''s state') -and $gameLog.Contains('the game''s IsPlayer test exists but is not used'))
    Record 'game memory: the player''s car is the vehicle the game''s race-progress object holds, and the first reading is logged' ($gameLog.Contains('the player''s car is the vehicle the game''s race-progress object holds') -and $gameLog.Contains('meters: found the player''s car (2 cars in memory)') -and $gameLog.Contains('meters: first reading from the game: '))
    Record 'rally: the stand-in''s drive, with no rally assist on any car, is logged as not the rally event' ($gameLog.Contains('meters: this drive is not the rally event (the game''s rally assist on 0 of the 2 cars on the track') -and -not $gameLog.Contains('this drive is the rally event'))
    Record 'game memory: nothing is reported wrong, and the skin is on screen' (-not $gameLog.Contains('meters: problem:') -and -not $gameLog.Contains('could not be read yet') -and -not $gameLog.Contains('frame code failed') -and $gameLog.Contains('meters: the skin "Pixel test" is on screen (100%, 8 elements)'))

    # 55b. The flight recorder ([meters] capture=1): the same stand-in game, with the recorder on. The log says where the file is, the file starts with the
    # magic and the block list, and holds records (the stand-in's car is too small for the real windows, so their flags are 0; a real game fills them).
    $title = '55b. meters: the flight recorder writes the car''s raw memory to a file when capture=1'
    Write-TestSkin $title 'pixel' 'good'
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_FAKE_GAME = '1'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_SCALE = '100'; RACING_MASTER_MOD_TEST_METERS_CORNER = 'top-left'; RACING_MASTER_MOD_TEST_METERS_MARGIN = '0' } @('[meters]', 'mode=on', 'skin=pixel', 'demo=0', 'corner=top-left', 'margin=0', 'scale=100', 'capture=1')
    $captureRoot = Join-Path (Join-Path $work ('lad-panel-' + ($title -replace '[^A-Za-z0-9]+', '-'))) 'RacingMasterMod\capture'
    $captureFile = Get-ChildItem $captureRoot -Filter 'capture-*.bin' -ErrorAction SilentlyContinue | Select-Object -First 1
    Record 'capture: the log says the flight recorder is on and where its file is, read only' ($panelRun.Log.Contains('meters: capture is on: four times a second while a car is driven') -and $panelRun.Log.Contains('(read only; at most 96 MB)'))
    $captureBytes = if ($captureFile) { [IO.File]::ReadAllBytes($captureFile.FullName) } else { @() }
    $captureText = if ($captureBytes.Length -gt 12) { [Text.Encoding]::ASCII.GetString($captureBytes, 0, [Math]::Min($captureBytes.Length, 6000)) } else { '' }
    Record 'capture: the file starts with RMMCAP01 and lists its blocks (state, car object and tyre array)' ($captureText.StartsWith('RMMCAP01') -and $captureText.Contains('block 20 kind T base 0xD0'))
    # The stand-in keeps the engine speed at 0x1618, so the layout shift is -0xE000: the engine region's window moves with it (0xF200 -> 0x1200), the velocity
    # window (a part the game update of 2026-12-02 left in place) does not, and the whole-state block keeps its studied size.
    Record 'capture: the windows follow the layout shift (engine region at 0x1200 for the stand-in''s -0xE000, velocity region unmoved at 0xD900)' ($captureText.Contains('layout shift: -0xE000 (the engine speed is at state +0x1618') -and $captureText.Contains('block 1 kind S base 0x1200 ') -and $captureText.Contains('block 2 kind S base 0xD900 ') -and $captureText.Contains('block 40 kind F base 0x0 size 0x46000'))
    Record 'capture: the file holds more than one record (REC1)' ($captureBytes.Length -gt 3000 -and ([Text.Encoding]::ASCII.GetString($captureBytes)).Split(@('REC1'), [StringSplitOptions]::None).Count -ge 3)
    Record 'capture: nothing is reported wrong' (-not $panelRun.Log.Contains('meters: problem:') -and -not $panelRun.Log.Contains('frame code failed') -and -not $panelRun.Log.Contains('could not be written'))

    # 56. The meter window (display=window): the skin is drawn by a thread of its own into a transparent window above the game, with its own
    # Direct3D device and Dear ImGui context. The host never shows it; the window's picture is saved (on a grey, as a bitmap) and checked.
    # Nothing of the skin may go through the game's frames (the host's "nothing is drawn" check), and the picture must hold the dials.
    $title = '56. meters: the sample skin normal in a window of its own'
    $skinRoot = Join-Path (Join-Path $work ('lad-panel-' + ($title -replace '[^A-Za-z0-9]+', '-'))) 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    $windowShot = Join-Path $work 'meters-window-normal.bmp'
    Remove-Item $windowShot -ErrorAction SilentlyContinue
    $panelRun = Invoke-PanelRun $title 'meters' '' @{ RACING_MASTER_MOD_LANG = 'en'; RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'nothing'; RACING_MASTER_MOD_TEST_METERS_WINDOW_SHOT = $windowShot } @('[meters]', 'mode=on', 'skin=normal', 'demo=1', 'display=window', 'rev_limit=9000')
    $windowLog = $panelRun.Log
    # What the thread costs, as the mod measured it in this run (printed for the person reading the output; not a pass or fail).
    foreach ($costLine in ($windowLog -split "`n" | Where-Object { $_ -match 'meters window cost|meters reading cost|looking for the car took' })) { Write-Host "    $costLine" }
    Record 'meter window: the window starts with its own device and context, and the log says the skin is drawn in a window' ($windowLog.Contains('meters window: started (own device, own drawing context') -and $windowLog.Contains('the skin is drawn in a window of its own above the game'))
    $windowPixels = 0
    $windowWidth = 0
    if ($windowLog -match 'meters window: test picture (\d+)x(\d+) saved, (\d+) of its pixels are not clear') { $windowWidth = [int]$Matches[1]; $windowPixels = [long]$Matches[3] }
    Record 'meter window: its picture has the skin''s size (554x340 at 100 percent) and holds both dials (more than 50,000 pixels that are not clear)' ($windowWidth -eq 554 -and $windowPixels -gt 50000)
    if (Test-Path $windowShot) {
        Add-Type -AssemblyName System.Drawing
        $windowBitmap = [System.Drawing.Bitmap]::FromFile($windowShot)
        $windowBitmap.Save((Join-Path $root 'out\screens\meters-window-normal.png'), [System.Drawing.Imaging.ImageFormat]::Png)
        $windowBitmap.Dispose()
    }
    Record 'meter window: nothing of the skin went through the game''s frames, and nothing was reported wrong' (-not $windowLog.Contains('meters window: a fault') -and -not $windowLog.Contains('meters window: the drawing failed') -and -not $windowLog.Contains('meters: problem:'))

    # 56b. The panel off and the meters in their window: nothing needs the game's present call, so nothing hooks it (no creation watch, no
    # patched table), and the window still finds the game's window by itself, loads what it needs and draws.
    $title = '56b. meters in a window with the panel off: no hook on the present call'
    $logRoot = Join-Path $work ('lad-' + ($title -replace '[^A-Za-z0-9]+', '-'))
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[panel]', 'mode=off', '', '[meters]', 'mode=on', 'skin=normal', 'demo=1', 'display=window', 'rev_limit=9000') 'utf8'
    $noHookShot = Join-Path $work 'meters-window-nohook.bmp'
    Remove-Item $noHookShot -ErrorAction SilentlyContinue
    $run = Invoke-Run $title (Join-Path $work 'testhost.exe') @('quick', $work, '6') ($flag + @{ RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_WINDOW_SHOT = $noHookShot }) $logRoot $false
    $noHookLog = Read-Log $run.Log
    Record 'no hook: the host ends cleanly' ($run.Exit -eq 0)
    Record 'no hook: the log says nothing hooks the game''s present call, and no hook or creation watch was installed' ($noHookLog.Contains('no hook on the game''s present call is installed') -and -not $noHookLog.Contains('attached to the frame presentation functions') -and -not $noHookLog.Contains('swap chain'))
    Record 'no hook: the meter window found the game window itself and drew the skin (more than 50,000 pixels that are not clear)' ($noHookLog -match 'meters window: test picture 554x340 saved, (\d{5,}) of its pixels are not clear' -and [long]$Matches[1] -gt 50000)

    # 56c. The meters-only build (out\hud\version.dll): no music engine, no panel, no hook at all. Its defaults turn the meters on with the
    # skin "normal", so the settings file holds only the demo drive. Host mode quick, a folder of its own with the hud DLL beside testhost.exe.
    $title = '56c. the meters-only build (out\hud)'
    $hudDll = Join-Path $root 'out\hud\version.dll'
    $hudWork = Join-Path $work 'hud-build'
    New-Item -ItemType Directory -Force $hudWork | Out-Null
    Copy-Item (Join-Path $work 'testhost.exe') $hudWork
    Copy-Item $hudDll (Join-Path $hudWork 'version.dll')
    $logRoot = Join-Path $work ('lad-' + ($title -replace '[^A-Za-z0-9]+', '-'))
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'rev_limit=9000') 'utf8'
    $hudShot = Join-Path $work 'meters-window-hud-build.bmp'
    Remove-Item $hudShot -ErrorAction SilentlyContinue
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('quick', $hudWork, '6') ($flag + @{ RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_WINDOW_SHOT = $hudShot }) $logRoot $false
    $hudLog = Read-Log $run.Log
    Record 'hud build: the host ends cleanly' ($run.Exit -eq 0)
    Record 'hud build: version 0.7.0 in the DLL''s resource and in the first log line' ([Diagnostics.FileVersionInfo]::GetVersionInfo($hudDll).FileVersion -eq '0.7.0' -and $hudLog.Contains('Racing Master Mod 0.7.0 (') -and $hudLog.Contains(' loaded into '))
    Record 'hud build: no music, no panel, no hook of any kind, and the log says so' ($hudLog.Contains('no music, no panel and no hook on the game''s present call in this build') -and -not $hudLog.Contains('panel:') -and -not $hudLog.Contains('music:') -and -not $hudLog.Contains('hook:') -and -not $hudLog.Contains('swap chain'))
    Record 'hud build: with no [meters] mode or skin written, the meters are on with the skin normal and draw it (more than 50,000 pixels that are not clear)' ($hudLog.Contains('meters: the skin "Normal" loaded') -and $hudLog -match 'meters window: test picture \d+x\d+ saved, (\d{5,}) of its pixels are not clear' -and [long]$Matches[1] -gt 50000)

    # 56d and 56e. The meters-only build with display=frame (the owner, 2026-12-04, docs/agent-notes/meters-in-frame-option.md): the skin is
    # drawn into the game's own frames, so screen sharing and recordings of the game see it. Only then does the hud build install the creation
    # watch and the frame hook. Host mode panel, script meters (expect shot): the host reads its own frame back and counts the skin's pixels,
    # and checks 14 pieces of its pipeline state after every present (P1). 56e puts the host's stand-in for NVIDIA Smooth Motion's layer
    # (fake_layer.cpp, as in run 47) between the host and its frames: the skin must be drawn in the game's own frame there too.
    foreach ($layerRun in @($false, $true)) {
        $title = if ($layerRun) { '56e. the meters-only build with display=frame, behind a layer between the game and its frames' } else { '56d. the meters-only build with display=frame' }
        $shotName = if ($layerRun) { 'meters-hud-frame-layer' } else { 'meters-hud-frame' }
        $logRoot = Join-Path $work ('lad-' + ($title -replace '[^A-Za-z0-9]+', '-'))
        $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
        New-Item -ItemType Directory -Force $skinRoot | Out-Null
        Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
        Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000') 'utf8'
        $frameEnv = @{ RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'shot'; RACING_MASTER_MOD_TEST_METERS_SHOT = $shotName }
        if ($layerRun) {
            $frameEnv.RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL = 'd3d11.dll'
            $frameEnv.RACING_MASTER_MOD_TEST_LAYER = '1'
            $frameEnv.RACING_MASTER_MOD_TEST_CREATION_GATE = 'RacingMasterMod.TestHost.Gate.' + ([guid]::NewGuid().ToString('N').Substring(0, 12))
        }
        $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', $shotName) ($flag + $frameEnv) $logRoot $false
        $frameLog = Read-Log $run.Log
        $prefix = if ($layerRun) { 'hud frame behind a layer' } else { 'hud frame' }
        Record "$($prefix): the host's checks pass (the skin drew more than 5,000 pixels into the host's own frame; the host's pipeline state unchanged after every present)" ($run.Exit -eq 0)
        Record "$($prefix): the log says display=frame installs the hook, the drawer starts on the frame thread, and nothing of the music or the panel is there" ($frameLog.Contains('display=frame: the meters are drawn into the game''s own frames, so a hook on the game''s present call is installed') -and $frameLog.Contains('attached to the frame presentation functions') -and $frameLog.Contains('meters: ready to draw in the game''s frames on thread') -and $frameLog.Contains('the skin is drawn through the game''s frames (display=frame)') -and -not $frameLog.Contains('panel:') -and -not $frameLog.Contains('music:') -and -not ($frameLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))
        if ($layerRun) {
            Record "$($prefix): the mod attached to the stand-in layer and says the meters are part of every frame the layer shows" (@($run.Lines -eq "stand-in layer in DXGI's factory table: yes").Count -eq 1 -and $frameLog.Contains('watch: the mod attached to that layer (testhost.exe)') -and $frameLog.Contains('draws the meters into the game''s own frame before that'))
        }
        $shotFile = Join-Path $hudWork "screens\$shotName.png"
        if (Test-Path $shotFile) { Copy-Item $shotFile (Join-Path $root "out\screens\$shotName.png") -Force }
    }

    # 56f. The owner's game (2026-12-04/05): NVIDIA's layer sits on top of the mod's creation watch, so the watch sees only the real swap
    # chain being made (at the layer's request) and never the stand-in the game is handed. The host's stand-in goes there too
    # (RACING_MASTER_MOD_TEST_LAYER=hidden), and the mod's log-only layer search (src/core/layer_search.h) must find it in memory:
    # an object whose function table is in the module that asked for the real swap chain (testhost.exe here) and that holds it.
    $title = '56f. hud with display=frame behind a layer the mod did not see made: the layer search finds it in memory'
    $logRoot = Join-Path $work 'laf-hidden-layer'
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000') 'utf8'
    $searchEnv = @{ RACING_MASTER_MOD_TEST_DEMO_TIME = '20'; RACING_MASTER_MOD_TEST_METERS_EXPECT = 'search'; RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL = 'd3d11.dll'; RACING_MASTER_MOD_TEST_LAYER = 'hidden' }
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', 'layer-search') ($flag + $searchEnv) $logRoot $false
    $searchLog = Read-Log $run.Log
    $handed = @($run.Lines | Where-Object { $_ -match "the stand-in object the host was handed: ([0-9A-F]{16})" } | ForEach-Object { $Matches[1] })
    $standIn = if ($handed.Count -eq 1) { $handed[0] } else { 'none' }
    Record 'layer search: the host was handed the stand-in, which sat on top of the mod''s watch, and the host''s checks pass' ($run.Exit -eq 0 -and @($run.Lines -eq "stand-in layer on top of the mod's watch: yes").Count -eq 1 -and $standIn -ne 'none')
    Record 'layer search: the mod did not see the stand-in made, says so, and draws on the frames the layer shows' ($searchLog.Contains('the mod did not see NVIDIA''s layer being made') -and -not $searchLog.Contains('watch: the mod attached to that layer') -and $searchLog.Contains('at the request of testhost.exe'))
    Record 'layer search: it ran once, read memory and was not cut short' (([regex]::Matches($searchLog, 'layer search: read \d+ MB of this process''s private memory')).Count -eq 1 -and -not $searchLog.Contains('STOPPED at the time or size limit') -and -not $searchLog.Contains('layer search: not run'))
    Record "layer search: the host's stand-in ($standIn) is a candidate, with its function table and Present in testhost.exe" ($searchLog -match "layer search: candidate \d+: object $standIn, the swap chain's address at \+0x[0-9A-F]+, function table testhost\.exe\+0x[0-9A-F]+ with (1[89]|[2-9]\d) entries in a row in its code \(a swap chain has 18, a swap chain 1 has 29\); Present testhost\.exe\+0x[0-9A-F]+")
    Record 'layer search: nothing in the log is a fault or a mistake' (-not ($searchLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))

    # 56g. The d3d11 probe (src/core/d3d11_probe.h, the owner's choice of 2026-12-13: draw into the game's frame before NVIDIA's layer takes
    # it; first learn how the layer takes it). The same set-up as 56f plus [debug] d3d11_probe=1. The host's stand-in layer copies the game's
    # hidden back buffer into the real swap chain's buffer 0 with CopyResource on its own thread (fake_layer.cpp) before each present; the probe
    # must record exactly that, with the textures and the presents, while the host's own checks (pipeline state, frames) still pass.
    $title = '56g. hud with display=frame behind a hidden layer, with the d3d11 probe on'
    $logRoot = Join-Path $work 'lag-d3d11-probe'
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000', '', '[debug]', 'd3d11_probe=1') 'utf8'
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', 'layer-search') ($flag + $searchEnv) $logRoot $false
    $probeLog = Read-Log $run.Log
    Record 'd3d11 probe: the host''s checks pass with the probe on (frames presented, the stand-in handed over)' ($run.Exit -eq 0)
    Record 'd3d11 probe: the log says it was asked for and went on, and every entry it tried was watched' ($probeLog.Contains('d3d11 probe: asked for ([debug] d3d11_probe=1); it starts once') -and $probeLog.Contains('d3d11 probe: on ([debug] d3d11_probe=1, log only)') -and $probeLog -match 'd3d11 probe: (\d+) of (\d+) entries watched' -and $Matches[1] -eq $Matches[2] -and [int]$Matches[1] -ge 9 -and -not $probeLog.Contains('could not be watched'))
    Record 'd3d11 probe: a block was written and the probe did not stop' ($probeLog -match 'd3d11 probe: (\d+) calls recorded so far' -and [long]$Matches[1] -gt 0 -and -not $probeLog.Contains('STOPPED after a fault'))
    Record 'd3d11 probe: the stand-in''s CopyResource has a call site in testhost.exe, seen at least 10 times (the probe follows d3d11 rewriting the context''s table)' ($probeLog -match 'd3d11 probe: call site \d+ at testhost\.exe\+0x[0-9A-F]+: CopyResource [1-9]\d+ times')
    Record 'd3d11 probe: the real swap chain''s buffer 0 was written into (the stand-in''s copy) and a game-sized texture read from' ($probeLog -match 'd3d11 probe: texture \d+ [0-9A-F]+ \(the swap chain''s buffer 0\): dimension 3, \d+x\d+, format \d+, [^;]*; read \d+, written [1-9]' -and $probeLog -match 'd3d11 probe: texture \d+ [0-9A-F]+: dimension 3, \d+x\d+, [^;]*; read [1-9]')
    Record 'd3d11 probe: the list of calls shows the copies and the presents' ($probeLog -match 'd3d11 probe:\s+\d+\.\d{3} CopyResource\s+thread' -and $probeLog -match 'd3d11 probe:\s+\d+\.\d{3} Present\s+thread')
    # Round 2 (after the game run of 2026-12-13): the calls carry the game's last full-size target and the fence, and a line counts the
    # entries watched again inside the calls d3d11 leaves watched (the host has no fences; the columns must still be there).
    Record 'd3d11 probe: each listed call names the game''s last full-size target and the fence with its value' ($probeLog -match 'd3d11 probe:\s+\d+\.\d{3} CopyResource\s+thread \d+ context \d+ site \d+ read -?\d+ written -?\d+ target -?\d+ game -?\d+ fence -?\d+ value \d+')
    Record 'd3d11 probe: a block counts the entries watched again inside the calls d3d11 leaves watched' ($probeLog.Contains('d3d11 probe: entries found put back and watched again inside the calls d3d11 leaves watched (before / after the call):'))
    # Round 3 (the owner's choice "test the cover-up guess", 2026-12-13): the probe's own fence, signalled after the meters at each present, is
    # sampled at the next one. The host has no fences of its own and no waits, so every present counts as the second of a pair; the probe's
    # fence must be there and must not stay behind at every sample (the host's graphics card finishes the meters long before the next present).
    Record 'd3d11 probe: the probe''s own fence is made and signalled after the meters' ($probeLog.Contains("the probe's own fence is signalled after the meters' drawing at each present (round 3)"))
    Record 'd3d11 probe: the fence samples are counted, and the probe''s own fence has caught up before the next present at least once' ($probeLog -match 'd3d11 probe: second present of a pair, before the meters, (\d+) samples in this block; per fence behind / ahead of what was asked: ours (\d+) / \d+' -and [long]$Matches[1] -gt 10 -and [long]$Matches[2] -lt [long]$Matches[1])
    Record 'd3d11 probe: each block counts the fence patterns it saw' ($probeLog -match 'd3d11 probe:   patterns \(fences 0-4 and ours; = equal, - behind, \+ ahead\): [=+-]{6} \d+')
    Record 'd3d11 probe: the latest fence samples are listed' ($probeLog -match 'd3d11 probe:\s+\d+\.\d{3} second, before the meters\s+f0 -?\d+ f1 -?\d+ f2 -?\d+ f3 -?\d+ f4 -?\d+ f5 -?\d+ ours -?\d+')
    Record 'd3d11 probe: nothing in the log is a fault or a mistake' (-not ($probeLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))

    # 56h. The frame list (src/core/frame_list.h, the owner's choice of 2026-12-13: list every present for the whole race and match it
    # with PresentMon's list). The same set-up as 56g with [debug] frame_list=1 instead of the probe: the file must hold every present the
    # hook saw, numbered without a gap, each with its three times in order, and the stand-in's presents of the real swap chain as drawn.
    # [debug] draw_delay_us=2000 rides along (the owner's delay test): the list must show the 2 ms between entering the hook and calling on.
    $title = '56h. hud with display=frame behind a hidden layer, with the frame list and a 2 ms draw delay'
    $logRoot = Join-Path $work 'lag-frame-list'
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000', '', '[debug]', 'frame_list=1', 'draw_delay_us=2000') 'utf8'
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', 'layer-search') ($flag + $searchEnv) $logRoot $false
    $listLog = Read-Log $run.Log
    $listFiles = @(Get-ChildItem (Join-Path $logRoot 'RacingMasterMod') -Filter 'frames-*.csv' -ErrorAction SilentlyContinue)
    $listLines = if ($listFiles.Count -eq 1) { @(Get-Content -LiteralPath $listFiles[0].FullName) } else { @() }
    $listRows = @($listLines | Select-Object -Skip 2 | ForEach-Object { , ($_ -split ',') })
    $numbered = $true; $ordered = $true; $drawnRows = 0; $shortDelays = 0
    $listFrequency = if ($listLines.Count -gt 0 -and $listLines[0] -match 'QueryPerformanceFrequency (\d+)') { [long]$Matches[1] } else { 0 }
    for ($i = 0; $i -lt $listRows.Count; $i++) {
        $f = $listRows[$i]
        if ($f.Count -ne 12 -or [long]$f[0] -ne $i) { $numbered = $false; break }
        if (-not ([long]$f[1] -le [long]$f[2] -and [long]$f[2] -le [long]$f[3] -and [long]$f[1] -gt 0)) { $ordered = $false }
        if ($f[10] -eq 'drawn') {
            $drawnRows++
            if ($listFrequency -le 0 -or ([long]$f[2] - [long]$f[1]) * 1000000 / $listFrequency -lt 2000) { $shortDelays++ }
        }
    }
    Write-Host "    frame list: $($listFiles.Count) file(s), $($listRows.Count) rows, $drawnRows drawn, $shortDelays drawn with less than 2 ms before calling on"
    Record 'frame list: the host''s checks pass with the list on' ($run.Exit -eq 0)
    Record 'frame list: the log names the file, and one frames-*.csv was made beside mod.log' ($listLog -match 'frame list: on \(\[debug\] frame_list=1\): every present the frame hook sees is written to .+\\frames-\d{8}-\d{6}\.csv' -and $listFiles.Count -eq 1)
    Record 'frame list: the file starts with the clock''s frequency and the column names' ($listLines.Count -gt 2 -and $listLines[0] -match '^# Racing Master Mod frame list; QueryPerformanceFrequency \d+; started ' -and $listLines[1] -eq 'number,enter_qpc,call_qpc,back_qpc,swap_chain,thread,entry,sync_interval,flags,via_layer,outcome,result')
    Record 'frame list: every present is there, numbered from 0 without a gap, each with its times in order' ($listRows.Count -gt 100 -and $numbered -and $ordered -and -not $listLog.Contains('presents were overwritten'))
    Record 'frame list: the presents the meters were drawn on are listed as drawn' ($drawnRows -gt 50)
    Record 'draw delay: the log says it is on, and every drawn present waited at least 2 ms before being passed on' ($listLog.Contains('settings: draw_delay_us=2000 under [debug]: the mod waits 2000 microseconds') -and $drawnRows -gt 0 -and $shortDelays -eq 0)
    Record 'frame list: nothing in the log is a fault or a mistake' (-not ($listLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))

    # 56i. Waiting for the meters' drawing (frame_draw.h, SetWaitForDraw; the owner's choice of 2026-12-14 after the delay test): with
    # Smooth Motion seen (the host's stand-in DLL), the drawing is followed by our fence, a Flush, and a wait on the frame thread until the
    # card has finished it (at most 4 ms). The host's own checks must still pass, and the 4-second line must count the waits, every one
    # of them as finished at once, finished in time or not finished, with at least one finished.
    $title = '56i. hud with display=frame behind a hidden layer, waiting for the meters'' drawing to finish (wait_for_draw_us=4000)'
    $logRoot = Join-Path $work 'lai-wait-for-draw'
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000', '', '[debug]', 'wait_for_draw_us=4000') 'utf8'
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', 'layer-search') ($flag + $searchEnv) $logRoot $false
    $waitLog = Read-Log $run.Log
    $waitLines = @([regex]::Matches($waitLog, 'draw wait: in the last 4 s, (\d+) drawings were waited for before their frame was passed on: (\d+) already finished on the graphics card, (\d+) finished within the limit, (\d+) not finished after 4000 microseconds'))
    $waited = 0; $finished = 0; $summed = $true
    foreach ($m in $waitLines) {
        $n = [long]$m.Groups[1].Value; $a = [long]$m.Groups[2].Value; $b = [long]$m.Groups[3].Value; $c = [long]$m.Groups[4].Value
        $waited += $n; $finished += $a + $b
        if ($a + $b + $c -ne $n) { $summed = $false }
    }
    Write-Host "    draw wait: $($waitLines.Count) line(s), $waited waits, $finished finished"
    Record 'draw wait: the host''s checks pass with the wait on (frames presented, the pipeline state unchanged)' ($run.Exit -eq 0)
    Record 'draw wait: the log says it is on, and its lines count the waits (each one finished at once, in time or not at all, most finished)' ($waitLog.Contains('settings: wait_for_draw_us=4000 under [debug]: with NVIDIA Smooth Motion, after drawing the mod waits') -and $waitLines.Count -ge 1 -and $waited -gt 20 -and $summed -and $finished * 2 -gt $waited)
    Record 'draw wait: nothing in the log is a fault or a mistake' (-not ($waitLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))

    # 56j. Three buffers (creation_watch.h, CreationWatchSetBuffers; the owner's choice of 2026-12-16): the guess is that NVIDIA Smooth
    # Motion writes its next picture into a buffer still on screen. The stand-in layer asks for the real swap chain with the host's 2 buffers;
    # the watch must make it with 3, say so, and the frame hook must bind to it (its first-frame line names 3 buffers) and draw the meters.
    $title = '56j. hud with display=frame behind a hidden layer, its swap chain made with 3 buffers (swap_chain_buffers=3)'
    $logRoot = Join-Path $work 'laj-three-buffers'
    $skinRoot = Join-Path $logRoot 'RacingMasterMod\skins'
    New-Item -ItemType Directory -Force $skinRoot | Out-Null
    Copy-Item (Join-Path $root 'skins\normal') (Join-Path $skinRoot 'normal') -Recurse
    Write-Ini (Join-Path $logRoot 'RacingMasterMod\settings.ini') @('[meters]', 'demo=1', 'display=frame', 'rev_limit=9000', '', '[debug]', 'swap_chain_buffers=3') 'utf8'
    $run = Invoke-Run $title (Join-Path $hudWork 'testhost.exe') @('panel', $hudWork, '10', 'meters', 'layer-search') ($flag + $searchEnv) $logRoot $false
    $bufLog = Read-Log $run.Log
    Record 'three buffers: the host''s checks pass with the swap chain made with 3 buffers' ($run.Exit -eq 0)
    Record 'three buffers: the log says the switch is on and that the swap chain asked for with 2 buffers was made with 3' ($bufLog.Contains('settings: swap_chain_buffers=3 under [debug]') -and $bufLog.Contains('watch: that swap chain was asked for with 2 buffers and made with 3 ([debug] swap_chain_buffers)'))
    Record 'three buffers: the frame hook bound to it (3 buffers) and the meters were drawn into its frames' ($bufLog -match 'first frame: \d+x\d+, format \d+, buffers 3,' -and $bufLog -match 'meters: ready to draw in the game''s frames on thread')
    Record 'three buffers: nothing in the log is a fault or a mistake' (-not ($bufLog -match 'IMGUI ASSERT|reported a mistake|meters: problem:|frame code failed'))


    Write-Host ''
    Write-Host 'Summary'
    foreach ($r in $results) { Write-Host ("  " + $(if ($r.Ok) { 'PASS' } else { 'FAIL' }) + "  $($r.Name)") }
    foreach ($s in $skipped) { Write-Host "  SKIPPED  $s" }
    foreach ($n in $notes) { Write-Host "  NOTE  $n" }
    $failed = @($results | Where-Object { -not $_.Ok }).Count
    Write-Host ''
    if ($Scope -ne 'all') { Write-Host "Scope: $Scope only (the music, panel, loader and media runs were not run; the whole suite runs before a merge, push or release)" }
    Write-Host ("$($results.Count - $failed) of $($results.Count) checks passed" + $(if ($failed) { "; $failed FAILED" } else { '' }) + $(if ($skipped.Count) { "; $($skipped.Count) skipped (listed above with the reason)" } else { '' }))
} finally {
    Remove-Item Env:\RACING_MASTER_MOD_TEST_HOST -ErrorAction SilentlyContinue
    Remove-Item Env:\RACING_MASTER_MOD_TEST_FAULT -ErrorAction SilentlyContinue
    foreach ($name in 'APP', 'SCRIPT', 'PICK') {
        Remove-Item "Env:\RACING_MASTER_MOD_TEST_MEDIA_$name" -ErrorAction SilentlyContinue
    }
    Remove-Item Env:\RACING_MASTER_MOD_TEST_FAKE_PLAYER_ID -ErrorAction SilentlyContinue
    $env:LOCALAPPDATA = $realLocalAppData
    # The panel screenshots outlive the temporary folder (out\ is not committed).
    $shots = Join-Path $work 'screens'
    if (Test-Path $shots) {
        $kept = Join-Path $root 'out\screens'
        New-Item -ItemType Directory -Force $kept | Out-Null
        Copy-Item (Join-Path $shots '*.png') $kept -Force
        Write-Host "Panel screenshots: $kept"
        $integrated = @(Get-ChildItem $shots -Filter 'integrated-*.png')
        if ($integrated.Count) {
            $preview = Join-Path $root 'out\preview\integrated'
            New-Item -ItemType Directory -Force $preview | Out-Null
            $integrated | Copy-Item -Destination $preview -Force
            Write-Host "End-to-end screenshots: $preview"
        }
    }
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { exit 1 } else { exit 0 }
