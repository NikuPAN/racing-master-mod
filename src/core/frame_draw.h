#pragma once
// Drawing with Dear ImGui into the game's own frame, the part every user of the frame shares: the music panel
// (src/music/panel/overlay.cpp) and, in the meters-only build, the meters' frame drawer (src/meters/frame). One user per DLL.
//
//   device objects   Dear ImGui's DX11 backend on the game's device and our own Direct3D 11.1 context state
//   per frame        the device (and whether the game changed it), buffer 0 of the swap chain, a render-target view on it
//                    (sRGB written through a plain view; HDR refused), the immediate context
//   Smooth Motion    taking turns with the game under Direct3D's own lock (NVIDIA's thread presents while the game draws)
//   drawing          our state swapped in, the backend draws, ClearState, the game's state swapped back bit for bit
//
// Frame thread only. Everything acquired goes into FrameRefs (src/core/frame.h), so the fault handler can give it back.
// The functions log nothing: each caller writes its own lines in its own words. Compiled with the Dear ImGui include folders.

#include <windows.h>

#include <d3d11.h>

struct FrameRefs;

namespace frame_draw {

enum class DeviceResult { Ok, BackendFailed, ShadersFailed, NoStateSwitching };

// Starts Dear ImGui's DX11 backend on `device` (the caller's ImGui context must be current), compiles its two shaders now,
// and makes our context state. `hr` gets the error of NoStateSwitching. On anything but Ok nothing is left started.
DeviceResult CreateDeviceObjects(ID3D11Device* device, HRESULT* hr);
void ReleaseDeviceObjects();
// The device the objects were made on (not AddRef'd for the caller), or null.
ID3D11Device* CurrentDevice();

enum class DeviceStep { Ok, NoDevice, Removed, Changed };
// refs.device for the swap chain. Removed: the game is recreating its device (do not touch the context). Changed: another
// device than CurrentDevice(); the caller moves its objects (ReleaseDeviceObjects, CreateDeviceObjects) before going on.
DeviceStep AcquireDevice(IDXGISwapChain* swapChain, FrameRefs& refs, HRESULT* hr);

// refs.backBuffer: buffer 0 of the swap chain, and its description.
bool AcquireBackBuffer(IDXGISwapChain* swapChain, FrameRefs& refs, D3D11_TEXTURE2D_DESC* desc, HRESULT* hr);

enum class TargetStep { Ok, Hdr, NoTarget, NoContext };
// refs.target, refs.context and refs.context1 for the back buffer described by `desc`. Hdr: a 16-bit float back buffer,
// which is not drawn into (the colours would be wrong).
TargetStep AcquireTarget(FrameRefs& refs, const D3D11_TEXTURE2D_DESC& desc, HRESULT* hr);

enum class TurnStep { Taken, NoLock };
// NVIDIA Smooth Motion: switches Direct3D's own lock on for the device (if it was off; `wasOn` says which) and enters it,
// so the game's calls wait while our state is on the context. refs.lock is set only once held. NoLock: the device has no
// such lock, so nothing may be drawn on this thread.
TurnStep TakeTurnsWithGame(FrameRefs& refs, bool* wasOn);

// Our state in, the render target bound, ImGui's draw data rendered (also uploads new glyphs), ClearState (our state lets go of
// the back buffer), the game's state back, refs.gameState released and nulled, then the lock left if held. `testFault`: the
// test host's deliberate fault (an access violation while our state is swapped in), never in the game. With the lock held
// (NVIDIA Smooth Motion) and SetSignalAfterDraw or SetWaitForDraw on, a fence of our own is signalled on the context before the
// lock is left; with SetWaitForDraw it returns only once the card has finished the drawing or the limit has passed.
void RenderSwapped(FrameRefs& refs, bool testFault);

// NVIDIA Smooth Motion (2026-12-13, docs/agent-notes/present-probe.md, "The recordings of round 3"): signal a fence of our own
// right after drawing on NVIDIA's thread. Round 3 of the d3d11 probe did exactly that, and the owner's two recordings with it
// lost the whole gauge in 0 and 2 frames where the two recordings of the same day without it lost it in 114 and 47. Why it
// helps is not known yet (a guess: the signal makes the driver hand our drawing to the graphics card at once). Nothing ever
// waits on the fence, so it cannot stall anything. Worker thread, before the frames: [debug] signal_after_draw, on by default.
void SetSignalAfterDraw(bool on);
// Whether that signal happens on this device (on, and the device has fences). Frame thread, for the callers' log lines.
bool SignalsAfterDraw();

// NVIDIA Smooth Motion (2026-12-14, present-probe.md, "Waiting for our own drawing"): after drawing, our fence is signalled and the
// work handed to the graphics card (Flush) under Direct3D's lock; with the lock left, the frame thread waits until the card reports
// the fence done or `microseconds` have passed (a busy wait: the frame thread must not sleep), and only then is the frame passed on.
// A test of whether the frame is shown before the card has finished the meters. Only our own fence and value, so a wait can never
// hang. 0 (the default) is off. Worker thread, before the frames: [debug] wait_for_draw_us.
void SetWaitForDraw(unsigned microseconds);
struct DrawWaitCounts {
    long long waits;        // drawings followed by a wait
    long long doneAtOnce;   // the card had finished at the first look
    long long doneInTime;   // finished within the limit, after some waiting
    long long timedOut;     // not finished at the limit; the frame was passed on anyway
    long long totalUs;      // time spent waiting, all waits together
    long long longestUs;    // the longest single wait
};
// The counts since the last call, which starts them again. Any thread (the workers, for their log line).
DrawWaitCounts TakeDrawWaitCounts();
// Takes the counts and words them for the log ("draw wait: in the last N s, ..."), so both workers write the same line.
void DescribeDrawWait(char* text, size_t size, unsigned seconds, unsigned limitUs);

}  // namespace frame_draw
