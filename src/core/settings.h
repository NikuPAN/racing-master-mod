#pragma once

#include <windows.h>

// Keys under [keys], in the order the panel's Command enum uses (src/music/panel/hotkeys.h).
enum UiKey { UiKeyPanel = 0, UiKeyStop, UiKeyPrevious, UiKeyPlayPause, UiKeyNext, UiKeyLoop, UiKeyShuffle, UiKeyCount };

// How much of the panel runs ([panel] mode). Value 1 was the old "display" test mode, removed for
// the public release (the owner: redundant once the mod had proven itself); the other values keep
// their numbers.
enum UiMode : unsigned {
    UiModeOff = 0,       // no panel: the loader alone, as in 0.2.0
    UiModeOn = 2,        // the full panel (default)
    // Minimal mode (0.3.2): the panel is drawn and the hotkeys work as GLOBAL hotkeys
    // (RegisterHotKey on the mod's own thread), but the mod never replaces the game window's
    // procedure. The smallest touch on the game while still showing a panel; for cautious players
    // weighing ban risk. The panel cannot be clicked (keys only). See src/music/panel/global_hotkeys.h.
    UiModeKeys = 3,
};

// Where the panel sits ([panel] corner). The numbers are what the panel stores; bottom centre was
// added in 0.3.1 as 4 and top centre in 0.3.2 as 5, so the older places keep their numbers. Every
// place is flush with the screen edges it touches (0.3.2, the owner's decision).
enum UiCorner : unsigned {
    UiCornerTopLeft = 0,
    UiCornerTopRight = 1,
    UiCornerBottomLeft = 2,
    UiCornerBottomRight = 3,
    UiCornerBottomCentre = 4,   // the default since 0.3.1 (the owner's choice: top-right covered the game's diamond counter)
    UiCornerTopCentre = 5,      // 0.3.2
    UiCornerCount = 6,
};

// The in-game panel's settings: the [panel] and [keys] sections.
struct UiSettings {
    unsigned mode = UiModeOn;
    unsigned language = 0;            // 0 = follow Windows (auto), 1 = English, 2 = Traditional Chinese
    unsigned textSize = 1;            // 0 small, 1 medium, 2 large; never pixels
    bool pauseWhenUnfocused = false;  // pause the music while the game is not the active app
    unsigned source = 0;              // 0 = the player's own files, 1 = another app's media session
    unsigned corner = UiCornerBottomCentre;   // a UiCorner
    bool compact = false;             // the one-row panel instead of the full one (0.3.2)
    bool mediaKeys = true;            // react to the keyboard's own media keys (local files only)
    // The key names as typed; the panel parses them and logs a refused one with the accepted names.
    char keys[UiKeyCount][32] = {"Insert", "F5", "F6", "F7", "F8", "F9", "F10"};
};

// The meters mod's settings: the [meters] section (src/meters). Off by default: a new feature does
// nothing until the player switches it on.
struct MeterSettings {
    bool enabled = false;
    // The skin: the name of a folder under %LOCALAPPDATA%\RacingMasterMod\skins. Empty = none chosen.
    char skin[64] = "";
    // Show the demo drive (src/meters/demo_source.h) instead of the player's car read from the game's memory
    // (src/meters/gamemem): lets a skin maker see a skin move without racing.
    bool demo = false;
    unsigned corner = UiCornerBottomRight;   // the same six places as the panel's (the owner, 2026-11-29: bottom right)
    unsigned scalePercent = 100;            // 25 to 400: the skin's size against its design size
    // How the skin reaches the screen: 0 = auto (a window of its own in the game, through the panel's frame in the test host), 1 = window, 2 = frame
    // (drawn into the game's frames through the panel, as before; the way for exclusive full screen).
    unsigned display = 0;
    unsigned margin = 24;                   // pixels from the screen edges the place touches, 0 to 500
    // The car's rev limit in rpm (1000 to 40000), 0 = not given. A fallback only: the mod reads the car's own
    // rev limit from the game's memory, and uses this number when that cannot be read (and for the demo drive).
    unsigned revLimit = 0;
    // [meters] capture=1: the flight recorder (src/meters/gamemem/flight_recorder.h), a diagnostic that writes raw windows of the player's car memory
    // to a file while a car is driven, to learn what else the game holds (boost, tyre temperatures, suspension, G-force). Off by default.
    bool capture = false;
    // [meters] boost_unit=psi (the owner, 2026-12-01): the boost gauge is numbered in psi instead of bar, and a skin may give another face picture for it (picture_psi=).
    bool boostPsi = false;
    // [meters] hotkeys=off (the owner, 2026-12-02): Ctrl+Shift+S switches to the next skin and Ctrl+Shift+G, B, T and P hide or show the G meter, the boost gauge, the tyres
    // and the power and torque, while the game is in front (src/meters/window). On by default; off for a player whose other programs use those keys.
    bool hotkeys = true;
};

struct Settings {
    // 0 = off (do nothing), 1 = on (default). A file's stage=2 is read as 1 (see settings.cpp).
    unsigned stage = 1;
    // [debug] present_probe=1: the present probe (present_probe.h), a diagnostic; off by default.
    bool presentProbe = false;
    // [debug] d3d11_probe=1: the d3d11 probe (d3d11_probe.h), a diagnostic of the hud build with display=frame; off by default.
    bool d3d11Probe = false;
    // [debug] signal_after_draw=0: no fence signal after drawing under NVIDIA Smooth Motion (frame_draw.h, SetSignalAfterDraw), for
    // comparing recordings with and without it; on by default.
    bool signalAfterDraw = true;
    // [debug] frame_list=1: the frame list (frame_list.h), every present the frame hook sees written to a file; off by default.
    bool frameList = false;
    // [debug] draw_delay_us=N (0 to 8000; 0, the default, is off): the frame thread waits N microseconds before the mod draws into a
    // game frame (present_hook.h, PresentHookSetDrawDelay). A test of the owner's of 2026-12-13: does the Smooth Motion blink go when
    // NVIDIA's own writing of the frame has more time to finish first (present-probe.md, "The two-list race").
    unsigned drawDelayUs = 0;
    // [debug] wait_for_draw_us=N (0 to 8000; 0, the default, is off): with NVIDIA Smooth Motion, after drawing the frame thread waits
    // until the graphics card has finished the drawing, at most N microseconds, before the frame is passed on (frame_draw.h,
    // SetWaitForDraw). The owner's choice of 2026-12-14 after the delay test: is the frame shown before the meters are finished?
    unsigned waitForDrawUs = 0;
    // [debug] swap_chain_buffers=N (3 or 4; 0, the default, is off): swap chains for the game's window are made with N buffers when
    // fewer were asked for (creation_watch.h, CreationWatchSetBuffers). The owner's choice of 2026-12-16 for the Smooth Motion blink.
    unsigned swapChainBuffers = 0;
    UiSettings ui;
    MeterSettings meters;
};

// Reads %LOCALAPPDATA%\RacingMasterMod\settings.ini first, then racing-master-mod.ini next to
// the DLL (values in that file win). Both understand UTF-8 with or without a byte order mark and
// UTF-16 in either byte order as Notepad writes it, with any line ending. Keys before the first
// [heading] count as [mod]. A missing file means defaults. A file that is there but cannot be
// read, or a stage value that is not 0 or 1 (2 is read as 1), switches the mod OFF and says why in the log.
// A file whose lines were all ignored gets a log line saying so. Call after LogOpen().
Settings ReadSettings(HMODULE self, const Settings* defaults = nullptr);   // defaults: what an unset key means (the meters-only build turns the meters on)

// Full path of the per-user settings file (empty when the folder is unknown). Also the file the
// panel writes its changed [panel] values back to.
const wchar_t* UserSettingsPath();

enum class IniFileState { Missing, Unreadable, Read };

// Loads a settings file as UTF-8 text (16 KB cap), decoding the byte order marks described
// above. `text` is only valid when the result is Read. *hadByteOrderMark tells a writer whether
// to put one back. Uses a static buffer: one caller at a time (the worker at start-up, later
// only the panel's settings writer thread).
IniFileState LoadIniFileText(const wchar_t* path, char* text, int textSize, DWORD* error, bool* hadByteOrderMark);
