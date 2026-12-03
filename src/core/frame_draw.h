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
// test host's deliberate fault (an access violation while our state is swapped in), never in the game.
void RenderSwapped(FrameRefs& refs, bool testFault);

}  // namespace frame_draw
