#pragma once

// A stand-in for a driver's layer between the game and its frames, shaped like NVIDIA Smooth
// Motion's (NvPresent64.dll) as far as the owner's game runs and that DLL's own text show it:
//
//   - it sits inside DXGI's swap chain creation and answers the game's request with an object of
//     its own, whose function table is not in dxgi.dll;
//   - that object hands the game a hidden back buffer to render into;
//   - when the game presents, a thread of the layer copies the hidden buffer into the real swap
//     chain and presents the real one, twice for every frame of the game (a made-up frame and the
//     real one).
//
// Unlike the real thing, the layer's thread only runs while the game's thread waits inside
// Present, so the two never use the device's context at the same moment. Nothing of NVIDIA's is
// used or loaded.

#include <d3d11.h>
#include <dxgi.h>

// Puts the layer into DXGI's factory table. Must run before the mod's own watch on that table
// (the mod waits for RACING_MASTER_MOD_TEST_CREATION_GATE), so that the mod sees what the layer
// hands back, as it would with a layer that sits inside DXGI's own code. From then on the swap
// chain the host makes for `gameWindow` is the layer's; every other one passes through untouched.
// With `afterTheMod` (run 56f) it waits for the mod's watch and goes on top of it instead, as NVIDIA's layer does in the owner's
// game: the mod then sees only the real swap chain being made, at the layer's request.
bool FakeLayerInstall(HWND gameWindow, bool afterTheMod);

struct FakeLayerCounts {
    long gamePresents;   // the host's presents to the layer's object
    long realPresents;   // the layer's presents of the real swap chain, all on the layer's own thread
    bool made;           // the host's swap chain was answered with the layer's object
};
FakeLayerCounts FakeLayerGetCounts();

// The real swap chain behind the layer's object (no reference added), or null.
IDXGISwapChain* FakeLayerRealChain();

// The object the host was handed in place of its swap chain (no reference added), or null.
void* FakeLayerObject();
