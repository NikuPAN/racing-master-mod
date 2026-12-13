# Builds out\version.dll (the mod), out\testhost.exe, out\bystander.exe, out\musictest.exe and out\meterstest.exe
# (developer test programs).
#
# Needs: Visual Studio with the C++ compiler (any edition, 2022 or newer). The Windows SDK and the
# music libraries are fetched by fetch-deps.ps1, so they do not have to be installed.
#
# Usage:  powershell -ExecutionPolicy Bypass -File build\build.ps1
#
# After linking, three gates run and fail the build if they do not hold:
#   1. version.dll imports KERNEL32.dll only. Everything else is delay-loaded, so a bystander
#      program that merely imports version.dll gets no extra DLL loaded. Only the DLLs in
#      $delayLoads may be delay-loaded, and each of them must actually appear: an empty or
#      unreadable dump, or a build that lost the music engine or the panel, fails instead of
#      passing. The media remote (src\music\remote) resolves combase, shell32 and advapi32 with
#      GetProcAddress at run time for the same reason; calling one of their functions directly
#      would fail this gate.
#   2. No "%ls" under src\: log lines are UTF-8 and wide strings go through LogUtf8().
#   3. No start-up constructor (dynamic initialiser) in the mod's own code: anything like that
#      would run inside every program that loads version.dll, not only inside the game.
#
# The music panel (src\music\panel) uses Dear ImGui (.deps\imgui-1.93.0, fetched by fetch-deps.ps1) and is
# compiled against the real music engine (src\music\engine\player.h, picker.h) and the real media remote.

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot

# --- locate the compiler -------------------------------------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw 'Visual Studio was not found. Install Visual Studio with "Desktop development with C++".'
}
$vsPath = & $vswhere -latest -products * -property installationPath
$msvcRoot = Join-Path $vsPath 'VC\Tools\MSVC'
if (-not (Test-Path $msvcRoot)) {
    throw "The C++ compiler is missing from $vsPath. Add the `"Desktop development with C++`" workload."
}
$msvc = Get-ChildItem $msvcRoot -Directory | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
$bin = Join-Path $msvc.FullName 'bin\Hostx64\x64'

# A partial Visual Studio install can have the compiler without its headers and libraries.
# In that case they are fetched into .deps\msvc instead.
$crt = $msvc.FullName
$needCrt = -not (Test-Path (Join-Path $crt 'include\vcruntime.h'))
if ($needCrt) {
    & (Join-Path $PSScriptRoot 'fetch-deps.ps1') -MsvcCrt
    $crt = Join-Path $root '.deps\msvc'
} else {
    & (Join-Path $PSScriptRoot 'fetch-deps.ps1')
}

# --- locate the SDK fetched into .deps ---------------------------------------------------------
$sdkInclude = Get-ChildItem (Join-Path $root '.deps\winsdk\c\Include') -Directory | Select-Object -First 1
$sdkBin = Join-Path $root ".deps\winsdk\c\bin\$($sdkInclude.Name)\x64"
$sdkLib = Join-Path $root '.deps\winsdk-x64\c'

$env:INCLUDE = @(
    (Join-Path $crt 'include'),
    (Join-Path $sdkInclude.FullName 'ucrt'),
    (Join-Path $sdkInclude.FullName 'um'),
    (Join-Path $sdkInclude.FullName 'shared'),
    # Raw WinRT ABI headers (windows.media.control.h) for src\music\remote. Not cppwinrt: C++/WinRT
    # needs C++ exceptions, and the mod is built without them.
    (Join-Path $sdkInclude.FullName 'winrt')
) -join ';'
$env:LIB = @(
    (Join-Path $crt 'lib\x64'),
    (Join-Path $sdkLib 'ucrt\x64'),
    (Join-Path $sdkLib 'um\x64')
) -join ';'

$out = Join-Path $root 'out'
$obj = Join-Path $root 'out\obj'
New-Item -ItemType Directory -Force $obj | Out-Null

function Invoke-Tool {
    param([string]$Exe, [string[]]$Arguments)
    & $Exe @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) {
        throw "$([IO.Path]::GetFileName($Exe)) failed with exit code $LASTEXITCODE"
    }
}

$cl = Join-Path $bin 'cl.exe'
$ml64 = Join-Path $bin 'ml64.exe'
$link = Join-Path $bin 'link.exe'
$lib = Join-Path $bin 'lib.exe'
$rc = Join-Path $sdkBin 'rc.exe'

# --- music libraries in .deps (fetched and hash-checked by fetch-deps.ps1) ------------------------
$deps = Join-Path $root '.deps'
$miniaudioDir = Join-Path $deps 'miniaudio-0.11.26'
$stbDir = Join-Path $deps 'stb-9f755b6'
$stbImageDir = Join-Path $deps 'stb-image-9f755b6'   # the meters' PNG decoder
$oggDir = Join-Path $deps 'libogg-1.3.6'
$opusDir = Join-Path $deps 'opus-1.6.1'
$opusfileDir = Join-Path $deps 'opusfile-0.12'
$vorbisDir = Join-Path $deps 'libvorbis-1.3.7'   # test program only
$musicIncludes = @("/I$miniaudioDir", "/I$stbDir", "/I$(Join-Path $oggDir 'include')", "/I$(Join-Path $opusDir 'include')",
                   "/I$(Join-Path $opusfileDir 'include')")

# /MT links the C runtime statically, so players need no extra runtime installer.
# /Zi with /Fd writes debug information into out\obj\vc.pdb (without /Fd the compiler would drop
# a vc140.pdb wherever the script was started from).
# /D_HAS_EXCEPTIONS=0: the mod is built without C++ exceptions; without this, ordinary STL calls
# such as vector::insert fail the build under /EHs-c- /WX. Running out of memory then ends the
# process instead of throwing, which with exceptions off was never recoverable anyway.
# /DNDEBUG: no assert() may stay live inside the game (a failed one shows a message box and ends
# the process). /utf-8: source files are UTF-8 (Chinese text in comments and test strings).
$cflags = @('/nologo', '/c', '/std:c++20', '/O2', '/W4', '/WX', '/EHs-c-', '/GR-', '/MT', '/GS', '/guard:cf',
            '/Zi', "/Fd$(Join-Path $obj 'vc.pdb')",
            '/DUNICODE', '/D_UNICODE', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS',
            '/D_HAS_EXCEPTIONS=0', '/DNDEBUG', '/utf-8')

# --- gate 2: no %ls in the mod's sources ------------------------------------------------------------
$wideFormat = Get-ChildItem (Join-Path $root 'src') -Recurse -File | Select-String -Pattern '%ls' -SimpleMatch
if ($wideFormat) {
    throw "src\ must not use %ls (log lines are UTF-8; pass wide strings through LogUtf8 and %s): $($wideFormat | ForEach-Object { "$($_.Path):$($_.LineNumber)" })"
}

# --- third-party C code ------------------------------------------------------------------------------
# Compiled at /W3, never /W4 (miniaudio's implementation fails /W4 with C4456 and C4244, measured in
# the design brief), always with /DNDEBUG: miniaudio maps its asserts to the C assert() and
# stb_vorbis calls it directly; /O2 and /MT do not switch assert() off, only NDEBUG does.
$tpFlags = @('/nologo', '/c', '/TC', '/O2', '/MT', '/GS', '/guard:cf', '/Z7', '/DNDEBUG', '/DWIN32_LEAN_AND_MEAN',
             '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS')
$tpObj = Join-Path $obj 'third_party'
New-Item -ItemType Directory -Force $tpObj | Out-Null

# miniaudio and stb_vorbis: one translation unit each, /W3 /WX (both are clean there).
$miniaudioObject = Join-Path $tpObj 'miniaudio_impl.obj'
Invoke-Tool $cl ($tpFlags + @('/W3', '/WX', "/I$miniaudioDir", "/I$(Join-Path $root 'src\music\engine')", "/Fo$miniaudioObject",
                              (Join-Path $root 'src\music\third_party\miniaudio_impl.c')))
$stbObject = Join-Path $tpObj 'stb_vorbis_impl.obj'
Invoke-Tool $cl ($tpFlags + @('/W3', '/WX', "/I$stbDir", "/Fo$stbObject", (Join-Path $root 'src\music\third_party\stb_vorbis_impl.c')))
# stb_image for the meters' skin pictures: PNG only, from memory (src\meters\third_party).
$stbImageObject = Join-Path $tpObj 'stb_image_impl.obj'
Invoke-Tool $cl ($tpFlags + @('/W3', '/WX', "/I$stbImageDir", "/Fo$stbImageObject", (Join-Path $root 'src\meters\third_party\stb_image_impl.c')))

# libogg, opus and opusfile: about 120 files, built into one static library, out\obj\xiph.lib.
# The file lists come from opus's own *_sources.mk files, so they follow the pinned release.
# Plain C only: no SIMD files, no run-time CPU detection, none of the optional neural-network
# features (deep packet-loss concealment, DRED, OSCE), no HTTP streaming in opusfile. The library
# is rebuilt only when it is missing or this recipe changed (the stamp file holds the recipe).
function Get-MkList([string]$File, [string]$Name) {
    $items = @()
    $inList = $false
    foreach ($line in Get-Content $File) {
        if (-not $inList) {
            if ($line -match "^$Name\s*=") { $inList = $true; $line = $line -replace "^$Name\s*=", '' } else { continue }
        }
        $continued = $line.TrimEnd().EndsWith('\')
        foreach ($word in ($line -replace '\\\s*$', '').Trim() -split '\s+') { if ($word) { $items += $word } }
        if (-not $continued) { break }
    }
    if (-not $items.Count) { throw "$Name was not found in $File; the opus release layout changed" }
    return $items
}
$xiphGroups = @(
    @{ Name = 'ogg'; Dir = $oggDir; Files = @('src\framing.c', 'src\bitwise.c'); Includes = @('include'); Defines = @() },
    @{ Name = 'celt'; Dir = $opusDir; Files = (Get-MkList (Join-Path $opusDir 'celt_sources.mk') 'CELT_SOURCES') },
    @{ Name = 'silk'; Dir = $opusDir; Files = (Get-MkList (Join-Path $opusDir 'silk_sources.mk') 'SILK_SOURCES') },
    @{ Name = 'silk_float'; Dir = $opusDir; Files = (Get-MkList (Join-Path $opusDir 'silk_sources.mk') 'SILK_SOURCES_FLOAT') },
    @{ Name = 'opus'; Dir = $opusDir; Files = ((Get-MkList (Join-Path $opusDir 'opus_sources.mk') 'OPUS_SOURCES') +
                                               (Get-MkList (Join-Path $opusDir 'opus_sources.mk') 'OPUS_SOURCES_FLOAT')) },
    @{ Name = 'opusfile'; Dir = $opusfileDir; Files = @('src\opusfile.c', 'src\info.c', 'src\internal.c', 'src\stream.c');
       Includes = @('include', (Join-Path $opusDir 'include'), (Join-Path $oggDir 'include')); Defines = @('/DOP_DISABLE_HTTP') }
)
$opusIncludes = @('include', 'celt', 'silk', 'silk\float', 'src', 'dnn')
$opusDefines = @('/DOPUS_BUILD', '/DUSE_ALLOCA', '/DHAVE_LRINT', '/DHAVE_LRINTF')
# /W3 without /WX here: these are upstream releases compiled as their authors ship them; a new
# compiler warning in their code must not stop the mod's build. Other warnings are still printed.
# C4244 (double to float, 64 to 32 bit, deliberate in their DSP code; dozens per build) and C4005
# (opusfile redefines WIN32_LEAN_AND_MEAN) are switched off so real news stays readable.
$xiphFlags = $tpFlags + @('/W3', '/MP', '/wd4244', '/wd4005')
$xiphLib = Join-Path $obj 'xiph.lib'
$xiphStamp = Join-Path $obj 'xiph.stamp'
$recipe = ($xiphFlags + $opusDefines + ($xiphGroups | ForEach-Object { $_.Name + ':' + ($_.Files -join ',') })) -join ' '
if (-not (Test-Path $xiphLib) -or -not (Test-Path $xiphStamp) -or (Get-Content $xiphStamp -Raw).Trim() -ne $recipe) {
    $xiphObjects = @()
    foreach ($group in $xiphGroups) {
        $groupObj = Join-Path $tpObj $group.Name
        if (Test-Path $groupObj) { Remove-Item $groupObj -Recurse -Force }
        New-Item -ItemType Directory -Force $groupObj | Out-Null
        $includes = if ($group.Includes) { $group.Includes } else { $opusIncludes }
        $defines = if ($null -ne $group.Defines) { $group.Defines } else { $opusDefines }
        $includeFlags = $includes | ForEach-Object { if ([IO.Path]::IsPathRooted($_)) { "/I$_" } else { "/I$(Join-Path $group.Dir $_)" } }
        $files = $group.Files | ForEach-Object { Join-Path $group.Dir ($_ -replace '/', '\') }
        # The doubled backslash survives PowerShell's quoting of a path with spaces ("...\" would
        # otherwise end in \", which the C runtime reads as an escaped quote).
        Invoke-Tool $cl ($xiphFlags + $includeFlags + $defines + @("/Fo$groupObj\\") + $files)
        $xiphObjects += (Get-ChildItem $groupObj -Filter '*.obj' | ForEach-Object { $_.FullName })
    }
    Invoke-Tool $lib (@('/nologo', "/OUT:$xiphLib") + $xiphObjects)
    Set-Content -Path $xiphStamp -Value $recipe -Encoding utf8
} else {
    Write-Host 'xiph.lib (libogg, opus, opusfile) is up to date'
}

# libvorbis with its encoder, for musictest.exe only: it makes the OGG Vorbis fixture, because
# Windows has no Vorbis encoder. version.dll decodes Vorbis with stb_vorbis and never links this.
$vorbisLib = Join-Path $obj 'vorbisenc.lib'
$vorbisStamp = Join-Path $obj 'vorbisenc.stamp'
$vorbisFiles = @('analysis', 'bitrate', 'block', 'codebook', 'envelope', 'floor0', 'floor1', 'info', 'lookup', 'lpc', 'lsp',
                 'mapping0', 'mdct', 'psy', 'registry', 'res0', 'sharedbook', 'smallft', 'synthesis', 'vorbisenc', 'window')
$vorbisRecipe = ($xiphFlags + $vorbisFiles) -join ' '
if (-not (Test-Path $vorbisLib) -or -not (Test-Path $vorbisStamp) -or (Get-Content $vorbisStamp -Raw).Trim() -ne $vorbisRecipe) {
    $vorbisObj = Join-Path $tpObj 'vorbis'
    if (Test-Path $vorbisObj) { Remove-Item $vorbisObj -Recurse -Force }
    New-Item -ItemType Directory -Force $vorbisObj | Out-Null
    Invoke-Tool $cl ($xiphFlags + @('/wd4267', '/wd4305', "/I$(Join-Path $vorbisDir 'include')", "/I$(Join-Path $vorbisDir 'lib')",
                                    "/I$(Join-Path $oggDir 'include')", "/Fo$vorbisObj\\") +
                     ($vorbisFiles | ForEach-Object { Join-Path $vorbisDir "lib\$_.c" }))
    Invoke-Tool $lib (@('/nologo', "/OUT:$vorbisLib") + (Get-ChildItem $vorbisObj -Filter '*.obj' | ForEach-Object { $_.FullName }))
    Set-Content -Path $vorbisStamp -Value $vorbisRecipe -Encoding utf8
} else {
    Write-Host 'vorbisenc.lib (test fixtures only) is up to date'
}

# --- the mod's own code ---------------------------------------------------------------------------
function Build-Objects([string[]]$Sources, [string[]]$Extra, [string]$ObjDir = $obj) {
    $built = @()
    New-Item -ItemType Directory -Force $ObjDir | Out-Null
    foreach ($source in $Sources) {
        $object = Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($source) + '.obj')
        Invoke-Tool $cl ($cflags + $Extra + @("/Fo$object", (Join-Path $root $source)))
        $built += $object
    }
    return $built
}

$loaderSources = @(
    'src\loader\dllmain.cpp',
    'src\loader\proxy.cpp',
    'src\core\log.cpp',
    'src\core\settings.cpp',
    'src\core\vtable_patch.cpp',
    'src\core\dxgi_probe.cpp',
    'src\core\creation_watch.cpp',
    'src\core\present_hook.cpp',
    'src\core\game_close.cpp',
    'src\core\present_probe.cpp',
    'src\core\smooth_motion.cpp',
    'src\core\layer_search.cpp',
    'src\core\d3d11_probe.cpp',
    'src\core\frame_list.cpp',
    'src\core\worker.cpp',
    'src\music\remote\remote.cpp',
    'src\music\remote\app_names.cpp'
)
# The music engine (src\music\engine). The worker starts it and the panel calls it.
$musicSources = @(
    'src\music\engine\player.cpp',
    'src\music\engine\audio_output.cpp',
    'src\music\engine\source.cpp',
    'src\music\engine\source_miniaudio.cpp',
    'src\music\engine\source_vorbis.cpp',
    'src\music\engine\source_opus.cpp',
    'src\music\engine\source_mf.cpp',
    'src\music\engine\tag_reader.cpp',
    'src\music\engine\loudness.cpp',
    'src\music\engine\shuffle.cpp',
    'src\music\engine\playlist_store.cpp',
    'src\music\engine\atomic_file.cpp',
    'src\music\engine\text.cpp',
    'src\music\engine\picker.cpp'
)
# The meters mod (src\meters): custom speedometer and tachometer skins. The pure logic (the demo drive,
# the skin format and its loader, with stb_image) is built here and also linked into meterstest.exe; the
# drawing glue (meters.cpp, skin_draw.cpp: Direct3D and Dear ImGui) is built after the panel's include
# folders are known, and goes into the DLL only.
$meterLogicSources = @(
    'src\meters\demo_source.cpp',
    'src\meters\rpm_scale.cpp',
    'src\meters\skin_parse.cpp',
    'src\meters\skin_load.cpp',
    'src\meters\gamemem\car_decode.cpp',
    'src\meters\gamemem\memread.cpp',
    'src\meters\gamemem\ue_reader.cpp',
    'src\meters\gamemem\car_source.cpp',
    'src\meters\gamemem\flight_recorder.cpp',
    'src\meters\gamemem\pro_data.cpp'
)
$loaderObjects = Build-Objects $loaderSources @()
$meterLogicObjects = @(Build-Objects $meterLogicSources @("/I$stbImageDir")) + @($stbImageObject)
$musicObjects = @(Build-Objects $musicSources $musicIncludes)

# The music panel and Dear ImGui. Same flags as the rest of the mod (so the standard library
# types the panel shares with the engine and the remote are compiled the same way on both sides),
# plus Dear ImGui's folders. IMGUI_USER_CONFIG selects src\music\panel\imconfig_mod.h for every file that
# includes imgui.h (the angle-bracket form needs no quoting through PowerShell). Dear ImGui is
# third-party code, but it compiles cleanly at /W4 /WX and is kept there.
$imgui = Join-Path $deps 'imgui-1.93.0'
if (-not (Test-Path (Join-Path $imgui 'imgui.h'))) {
    throw "Dear ImGui is missing from $imgui. Run build\fetch-deps.ps1."
}
$uiIncludes = @('/DIMGUI_USER_CONFIG=<imconfig_mod.h>', "/I$(Join-Path $root 'src\music\panel')", "/I$imgui",
                "/I$(Join-Path $imgui 'backends')")
$imguiObjects = @(Build-Objects @('.deps\imgui-1.93.0\imgui.cpp', '.deps\imgui-1.93.0\imgui_draw.cpp',
                                  '.deps\imgui-1.93.0\imgui_tables.cpp', '.deps\imgui-1.93.0\imgui_widgets.cpp',
                                  '.deps\imgui-1.93.0\backends\imgui_impl_dx11.cpp') $uiIncludes)
# src\core\frame_draw.cpp (drawing into the game's frame, shared by the panel and the meters' frame drawer) needs Dear ImGui's
# folders, so it is built here with the panel rather than with the loader.
$uiSources = @(
    'src\core\frame_draw.cpp',
    'src\music\panel\imgui_errors.cpp',
    'src\music\panel\fonts.cpp',
    'src\music\panel\scale.cpp',
    'src\music\panel\hotkeys.cpp',
    'src\music\panel\input_wndproc.cpp',
    'src\music\panel\global_hotkeys.cpp',
    'src\music\panel\ui_settings.cpp',
    'src\music\panel\other_app.cpp',
    'src\music\panel\panel.cpp',
    'src\music\panel\overlay.cpp'
)
$uiObjects = @(Build-Objects $uiSources $uiIncludes)

# The meters' drawing glue: it registers with the panel's frame (overlay.h) and draws with Dear ImGui.
$meterGlueSources = @(
    'src\meters\meters.cpp',
    'src\meters\skin_draw.cpp',
    'src\meters\window\meter_window.cpp'
)
$meterGlueObjects = @(Build-Objects $meterGlueSources $uiIncludes)
$meterObjects = $meterLogicObjects + $meterGlueObjects

$asmObject = Join-Path $obj 'proxy_exports.obj'
Invoke-Tool $ml64 @('/nologo', '/c', "/Fo$asmObject", (Join-Path $root 'src\loader\proxy_exports.asm'))
$resObject = Join-Path $obj 'version.res'
Invoke-Tool $rc @('/nologo', "/fo$resObject", (Join-Path $root 'src\loader\version.rc'))

# /DEBUG writes out\version.pdb so a fault offset from the log can be turned into a source line.
# /PDBALTPATH keeps the build folder (and the user name in it) out of the published DLL.
# /OPT:REF /OPT:ICF stay explicit because /DEBUG would otherwise switch them off.
# Every system DLL beyond kernel32 is delay-loaded: user32 (the frame hook's window checks and the
# panel's window procedure), d3dcompiler_47 (the panel's two shaders; the panel loads it by full
# path from the worker) and, for the music engine, ole32 (COM), shell32 (file dialog), mfplat and
# mfreadwrite (M4A/AAC through Media Foundation). They load only when first needed inside the
# game; a bystander program that imports version.dll gets none of them. Media Foundation is absent
# on Windows "N" editions: as a normal import it would stop version.dll, and so the game, from
# loading there. Never ship the PDB.
# The DLL names in the spelling the import dump prints them. Gate 1 below insists on exactly this
# list, so a new delay-loaded DLL is a conscious change here.
$delayLoads = @('USER32.dll', 'ole32.dll', 'SHELL32.dll', 'MFPlat.DLL', 'MFReadWrite.dll', 'd3dcompiler_47.dll')
$musicLibs = @('ole32.lib', 'shell32.lib', 'mfplat.lib', 'mfreadwrite.lib', 'mfuuid.lib', 'propsys.lib')
$dllMusic = $musicLibs + $musicObjects + @($miniaudioObject, $stbObject, $xiphLib)
$dllPanel = @('d3dcompiler.lib') + $uiObjects + $imguiObjects
$dll = Join-Path $out 'version.dll'
Invoke-Tool $link (@('/nologo', '/DLL', "/OUT:$dll",
    "/DEF:$(Join-Path $root 'src\loader\version.def')", "/IMPLIB:$(Join-Path $obj 'version_proxy.lib')",
    '/DEBUG', "/PDB:$(Join-Path $out 'version.pdb')", '/PDBALTPATH:version.pdb', "/MAP:$(Join-Path $out 'version.map')",
    '/OPT:REF', '/OPT:ICF', '/guard:cf', '/DYNAMICBASE', '/NXCOMPAT') +
    ($delayLoads | ForEach-Object { "/DELAYLOAD:$_" }) + @('kernel32.lib', 'user32.lib', 'delayimp.lib') +
    $loaderObjects + $meterObjects + $dllMusic + $dllPanel + @($asmObject, $resObject))

# The three gates, for one variant's DLL ($Label names it in messages). The delay-load list is per variant: a build that
# lost a part it should hold (the music engine, the panel) fails on a missing delay-load instead of passing.
function Test-ModDll([string]$Label, [string]$Dll, [string[]]$DelayLoads, [string]$MapFile, [string[]]$OwnObjects) {
    # --- gate 1: static imports are KERNEL32.dll only; delay-loads are the allowed list -------------------
    # link.exe /DUMP is dumpbin; the fetched SDK has no dumpbin.exe of its own.
    # The gate must see a usable dump before it can pass: an empty import list (wrong link.exe path,
    # changed output format) would otherwise pass for "no extra imports".
    $eager = @()
    $delayed = @()
    $inDelay = $false
    $dump = @(& $link /DUMP /NOLOGO /IMPORTS $Dll)
    $dumpExit = $LASTEXITCODE
    foreach ($line in $dump) {
        if ($line -match 'delay load imports') { $inDelay = $true }
        if ($line -match '^\s{4}(\S+\.dll)\s*$') {
            if ($inDelay) { $delayed += $Matches[1] } else { $eager += $Matches[1] }
        }
    }
    if ($dumpExit -ne 0 -or $eager -notcontains 'KERNEL32.dll') {
        throw "The import dump of $Label produced no usable import list (exit code $dumpExit, $($dump.Count) lines); the KERNEL32-only gate could not be checked."
    }
    $extra = @($eager | Where-Object { $_ -ne 'KERNEL32.dll' })
    if ($extra.Count) {
        throw "$Label must import KERNEL32.dll only; also found: $($extra -join ', '). Delay-load it (/DELAYLOAD) or call it through LoadLibraryW from the worker thread."
    }
    $unexpected = @($delayed | Where-Object { $DelayLoads -notcontains $_ })
    if ($unexpected.Count) {
        throw "$Label delay-loads DLLs that are not on the list in build.ps1: $($unexpected -join ', '). Add them to `$DelayLoads only after checking they exist on every Windows edition the mod supports."
    }
    $missing = @($DelayLoads | Where-Object { $delayed -notcontains $_ })
    if ($missing.Count) {
        throw "$Label should delay-load $($missing -join ', '), but the import dump lists these delay-loaded DLLs: '$($delayed -join ', ')'. Check the /DELAYLOAD lines and that the music engine and the panel are still linked in."
    }
    Write-Host "$Label static imports: $($eager -join ', '); delay-loaded: $($delayed -join ', ')"

    # --- gate 3: no start-up constructors in the mod's own code -------------------------------------------
    # The compiler names a dynamic initialiser "??__E<name>"; the map file lists the object it came from.
    # The panel's own files are checked too; Dear ImGui's are not (third-party code).
    $ownObjects = @($OwnObjects | ForEach-Object { [IO.Path]::GetFileName($_) })
    $initialisers = @(Get-Content $MapFile | Where-Object { $_ -match '\?\?__E' } |
        Where-Object { $line = $_; $ownObjects | Where-Object { $line -match [regex]::Escape($_) } })
    if ($initialisers.Count) {
        throw "$Label has start-up constructors in the mod's own code (they would run in every program that loads it); use function-local statics or constant initialisation instead: $($initialisers -join '; ')"
    }
}

Test-ModDll 'version.dll' $dll $delayLoads (Join-Path $out 'version.map') ($loaderObjects + $meterObjects + $musicObjects + $uiObjects)

# --- the other variants (docs\agent-notes\builds.md) ---------------------------------------------------------------
# out\version.dll above is the "all" build: the music player, the panel and the meters; the test programs use it. The folders out\all,
# out\music and out\hud each hold one DLL named version.dll, so the owner (or a player) copies the file from the folder of the build
# wanted. Only one of them can sit in the game folder: they are the same file name.
function Copy-Variant([string]$Name, [string]$Source) {
    $dir = Join-Path $out $Name
    New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item $Source (Join-Path $dir 'version.dll') -Force
    return (Join-Path $dir 'version.dll')
}
$builtVariants = @((Copy-Variant 'all' $dll))

# music: the music player and its panel; no meters (worker.cpp with RMM_NO_METERS, none of src\meters, no PNG decoder).
$musicVariantObj = Join-Path $obj 'variant-music'
$musicWorker = @(Build-Objects @('src\core\worker.cpp') @('/DRMM_NO_METERS') $musicVariantObj)
$musicLoader = @($loaderObjects | Where-Object { [IO.Path]::GetFileName($_) -ne 'worker.obj' }) + $musicWorker
$musicDll = Join-Path $musicVariantObj 'version.dll'
Invoke-Tool $link (@('/nologo', '/DLL', "/OUT:$musicDll",
    "/DEF:$(Join-Path $root 'src\loader\version.def')", "/IMPLIB:$(Join-Path $musicVariantObj 'version_proxy.lib')",
    '/DEBUG', "/PDB:$(Join-Path $musicVariantObj 'version.pdb')", '/PDBALTPATH:version.pdb', "/MAP:$(Join-Path $musicVariantObj 'version.map')",
    '/OPT:REF', '/OPT:ICF', '/guard:cf', '/DYNAMICBASE', '/NXCOMPAT') +
    ($delayLoads | ForEach-Object { "/DELAYLOAD:$_" }) + @('kernel32.lib', 'user32.lib', 'delayimp.lib') +
    $musicLoader + $dllMusic + $dllPanel + @($asmObject, $resObject))
Test-ModDll 'out\music\version.dll' $musicDll $delayLoads (Join-Path $musicVariantObj 'version.map') ($musicLoader + $musicObjects + $uiObjects)
$builtVariants += (Copy-Variant 'music' $musicDll)

# hud: the speedometer and tachometer only (src\core\worker_hud.cpp replaces worker.cpp; RMM_HUD_ONLY drops the panel's frame route).
# No music engine, no media remote, no panel, no hook on the game's present call, no creation watch, no window procedure; only the files
# the meter window needs from the panel's folder (Dear ImGui's error policy). Direct3D, user32 and the shader compiler are all it loads.
$hudVariantObj = Join-Path $obj 'variant-hud'
# The frame hook's core files are linked too; the worker installs them only with [meters] display=frame (the default draws in a window).
$hudNames = @('dllmain.obj', 'proxy.obj', 'log.obj', 'settings.obj', 'vtable_patch.obj', 'dxgi_probe.obj', 'creation_watch.obj',
              'present_hook.obj', 'present_probe.obj', 'smooth_motion.obj', 'layer_search.obj', 'd3d11_probe.obj',
              'frame_list.obj')
$hudLoader = @($loaderObjects | Where-Object { $hudNames -contains [IO.Path]::GetFileName($_) }) + @(Build-Objects @('src\core\worker_hud.cpp') @() $hudVariantObj)
$hudGlue = @(Build-Objects ($meterGlueSources + @('src\meters\frame\meter_frame.cpp')) ($uiIncludes + @('/DRMM_HUD_ONLY')) $hudVariantObj)
$hudErrors = @($uiObjects | Where-Object { @('imgui_errors.obj', 'frame_draw.obj') -contains [IO.Path]::GetFileName($_) })
$hudResObject = Join-Path $hudVariantObj 'version.res'
Invoke-Tool $rc @('/nologo', '/DRMM_HUD', "/fo$hudResObject", (Join-Path $root 'src\loader\version.rc'))
$hudDelayLoads = @('USER32.dll', 'd3dcompiler_47.dll')
$hudDll = Join-Path $hudVariantObj 'version.dll'
Invoke-Tool $link (@('/nologo', '/DLL', "/OUT:$hudDll",
    "/DEF:$(Join-Path $root 'src\loader\version.def')", "/IMPLIB:$(Join-Path $hudVariantObj 'version_proxy.lib')",
    '/DEBUG', "/PDB:$(Join-Path $hudVariantObj 'version.pdb')", '/PDBALTPATH:version.pdb', "/MAP:$(Join-Path $hudVariantObj 'version.map')",
    '/OPT:REF', '/OPT:ICF', '/guard:cf', '/DYNAMICBASE', '/NXCOMPAT') +
    ($hudDelayLoads | ForEach-Object { "/DELAYLOAD:$_" }) + @('kernel32.lib', 'user32.lib', 'delayimp.lib', 'd3dcompiler.lib') +
    $hudLoader + $meterLogicObjects + $hudGlue + $hudErrors + $imguiObjects + @($asmObject, $hudResObject))
Test-ModDll 'out\hud\version.dll' $hudDll $hudDelayLoads (Join-Path $hudVariantObj 'version.map') ($hudLoader + $meterLogicObjects + $hudGlue + $hudErrors)
$builtVariants += (Copy-Variant 'hud' $hudDll)

# --- developer test programs ----------------------------------------------------------------------------
$hostFlags = @('/nologo', '/c', '/std:c++20', '/O2', '/W4', '/WX', '/EHsc', '/MT', '/DUNICODE', '/D_UNICODE',
    '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS')
$hostObject = Join-Path $obj 'testhost.obj'
# /I src: testhost.cpp reads the meters' demo drive (src\meters\demo_source.h) to know what a skin must show.
Invoke-Tool $cl ($hostFlags + @("/I$(Join-Path $root 'src')", "/Fo$hostObject", (Join-Path $root 'tools\testhost\testhost.cpp')))
# The silent fake media player for the remote-control tests (runtimeobject.lib and shell32.lib
# come in through #pragma comment in fake_player.cpp). The panel's screenshots need
# windowscodecs and ole32, its pipeline-state check d3dcompiler.
$fakeObject = Join-Path $obj 'fake_player.obj'
Invoke-Tool $cl ($hostFlags + @("/Fo$fakeObject", (Join-Path $root 'tools\testhost\music\fake_player.cpp')))
# The stand-in for a driver's layer between the game and its frames (run 47; dxgi.lib comes in
# through #pragma comment in fake_layer.cpp).
$layerObject = Join-Path $obj 'fake_layer.obj'
Invoke-Tool $cl ($hostFlags + @("/Fo$layerObject", (Join-Path $root 'tools\testhost\fake_layer.cpp')))
# The stand-in for the game's memory (tools\testhost\meters\fake_game.h): the host builds it when the test asks, and the
# mod's car reader finds it in the host's data the way it finds the real tables in the game.
$fakeGameObject = Join-Path $obj 'fake_game_host.obj'
Invoke-Tool $cl ($hostFlags + @("/Fo$fakeGameObject", (Join-Path $root 'tools\testhost\meters\fake_game.cpp')))
Invoke-Tool $link @('/nologo', "/OUT:$(Join-Path $out 'testhost.exe')", '/SUBSYSTEM:CONSOLE', $hostObject, $fakeObject,
    $layerObject, $fakeGameObject, (Join-Path $obj 'demo_source.obj'), 'd3dcompiler.lib', 'windowscodecs.lib', 'ole32.lib')

$bystanderObject = Join-Path $obj 'bystander.obj'
Invoke-Tool $cl ($hostFlags + @("/Fo$bystanderObject", (Join-Path $root 'tools\testhost\bystander.cpp')))
Invoke-Tool $link @('/nologo', "/OUT:$(Join-Path $out 'bystander.exe')", '/SUBSYSTEM:CONSOLE', $bystanderObject)

# musictest.exe links the very same engine objects that go into version.dll and runs them without
# a sound device (see tools\testhost\music\musictest.cpp). Same flags as the mod, so the STL is built the
# same way on both sides. Media Foundation is imported normally here: a test program on this PC.
# One file per area of the engine; each registers its own cases (see musictest.h). It also links
# the media remote's app names (src\music\remote\app_names.cpp: plain functions, no Windows media calls).
$musicTestSources = @(
    'tools\testhost\music\musictest.cpp',
    'tools\testhost\music\musictest_fixtures.cpp',
    'tools\testhost\music\musictest_text.cpp',
    'tools\testhost\music\musictest_logic.cpp',
    'tools\testhost\music\musictest_miniaudio.cpp',
    'tools\testhost\music\musictest_vorbis.cpp',
    'tools\testhost\music\musictest_mf.cpp',
    'tools\testhost\music\musictest_opus.cpp',
    'tools\testhost\music\musictest_store.cpp',
    'tools\testhost\music\musictest_engine.cpp',
    'tools\testhost\music\musictest_loudness.cpp',
    'tools\testhost\music\musictest_shuffle.cpp',
    'tools\testhost\music\musictest_picker.cpp',
    'tools\testhost\music\musictest_appnames.cpp'
)
$musicTestObjects = Build-Objects $musicTestSources ($musicIncludes + @("/I$(Join-Path $root 'src')", "/I$(Join-Path $vorbisDir 'include')"))
$engineObjects = $musicObjects
Invoke-Tool $link (@('/nologo', "/OUT:$(Join-Path $out 'musictest.exe')", '/SUBSYSTEM:CONSOLE', '/DEBUG',
    "/PDB:$(Join-Path $obj 'musictest.pdb')", '/OPT:REF', 'kernel32.lib', 'user32.lib') + $musicLibs +
    $musicTestObjects + @((Join-Path $obj 'log.obj'), (Join-Path $obj 'app_names.obj')) + $engineObjects + @($miniaudioObject, $stbObject, $xiphLib, $vorbisLib))

# meterstest.exe: silent tests for the meters mod's pure logic (no window, no GPU, no game). It links the
# same meter objects that go into version.dll and the log, with the mod's own flags.
$meterTestSources = @(
    'tools\testhost\meters\meterstest.cpp',
    'tools\testhost\meters\meterstest_telemetry.cpp',
    'tools\testhost\meters\meterstest_demo.cpp',
    'tools\testhost\meters\meterstest_rpm_scale.cpp',
    'tools\testhost\meters\meterstest_pro.cpp',
    'tools\testhost\meters\meterstest_push.cpp',
    'tools\testhost\meters\meterstest_png.cpp',
    'tools\testhost\meters\meterstest_skin.cpp',
    'tools\testhost\meters\meterstest_skin_load.cpp',
    'tools\testhost\meters\meterstest_decode.cpp',
    'tools\testhost\meters\meterstest_gamemem.cpp',
    'tools\testhost\meters\fake_game.cpp',
    'tools\testhost\meters\meterstest_fixture.cpp'
)
$meterTestObjects = Build-Objects $meterTestSources @("/I$(Join-Path $root 'src')")
Invoke-Tool $link (@('/nologo', "/OUT:$(Join-Path $out 'meterstest.exe')", '/SUBSYSTEM:CONSOLE', '/DEBUG',
    "/PDB:$(Join-Path $obj 'meterstest.pdb')", '/OPT:REF', 'kernel32.lib', 'user32.lib') + $meterTestObjects +
    $meterLogicObjects + @((Join-Path $obj 'log.obj')))

# gamecheck.exe: maps the installed game's executable (never starts it) and runs the meters' getter search on it, to see
# whether a game update changed the code the car reader relies on (tools\testhost\meters\gamecheck.cpp). Developer tool.
$gameCheckObjects = Build-Objects @('tools\testhost\meters\gamecheck.cpp') @("/I$(Join-Path $root 'src')")
Invoke-Tool $link (@('/nologo', "/OUT:$(Join-Path $out 'gamecheck.exe')", '/SUBSYSTEM:CONSOLE', '/DEBUG',
    "/PDB:$(Join-Path $obj 'gamecheck.pdb')", '/OPT:REF', 'kernel32.lib', 'user32.lib') + $gameCheckObjects +
    $meterLogicObjects + @((Join-Path $obj 'log.obj')))

Write-Host ''
Write-Host "Built: $dll  (the test programs use this one)"
foreach ($variantDll in $builtVariants) { Write-Host "Built: $variantDll" }
Write-Host "Built: $(Join-Path $out 'testhost.exe')"
Write-Host "Built: $(Join-Path $out 'bystander.exe')"
Write-Host "Built: $(Join-Path $out 'musictest.exe')"
Write-Host "Built: $(Join-Path $out 'meterstest.exe')"
Write-Host "Built: $(Join-Path $out 'gamecheck.exe')"
