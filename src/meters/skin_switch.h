#pragma once

// Which skin the hotkey switches to (pure logic, tested in tools/testhost/meters).

#include <cwchar>
#include <string>
#include <vector>

namespace meters {

// The name after `current` in `names` (the skins' folder names, sorted), wrapping round to the first; the first when `current` is not in the list;
// empty when there are none. The comparison ignores letter case, as Windows folder names do.
inline std::wstring NextSkinName(const std::vector<std::wstring>& names, const std::wstring& current) {
    if (names.empty()) return std::wstring();
    for (size_t i = 0; i < names.size(); ++i) {
        if (_wcsicmp(names[i].c_str(), current.c_str()) == 0) return names[(i + 1) % names.size()];
    }
    return names[0];
}

}  // namespace meters
