#include "smooth_motion.h"

#include "present_hook.h"

#include "../music/panel/overlay.h"

bool SmoothMotionCheck::Tick(bool testHost) {
    if (seen_) {
        return false;
    }
    if (!name_[0]) {
        lstrcpyW(name_, L"NvPresent64.dll");
        wchar_t test[64] = L"";
        const DWORD n = testHost ? GetEnvironmentVariableW(L"RACING_MASTER_MOD_TEST_SMOOTH_MOTION_DLL", test, 64) : 0;
        if (n > 0 && n < 64) {
            lstrcpyW(name_, test);
        }
    }
    if (!GetModuleHandleW(name_)) {
        return false;
    }
    seen_ = true;
    PanelSmoothMotionSeen();
    PresentHookQuickThreadMoves();
    return true;
}
