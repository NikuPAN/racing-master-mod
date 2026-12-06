// A skin folder on disk: skin.ini and the PNG pictures it names (skin.h has the rules).

#include "skin.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

// PNG only, from memory, no standard I/O: the same switches as third_party/stb_image_impl.c.
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"

namespace meters {

namespace {

void Say(std::vector<SkinMessage>* messages, bool fatal, const char* format, ...) {
    char body[640];
    va_list args;
    va_start(args, format);
    vsnprintf(body, sizeof(body), format, args);
    va_end(args);
    SkinMessage m;
    m.line = 0;
    m.fatal = fatal;
    m.text = body;
    if (messages) messages->push_back(m);
}

std::wstring Widen(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &wide[0], n);
    return wide;
}

std::string Narrow(const std::wstring& wide) {
    if (wide.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &utf8[0], n, nullptr, nullptr);
    return utf8;
}

// Whole file into memory, refusing one larger than `limit` before reading it. On failure *why is a
// short plain reason.
bool ReadWholeFile(const std::wstring& path, size_t limit, std::vector<uint8_t>* out, std::string* why) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        *why = (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) ? "the file is not there"
                                                                              : "the file could not be opened";
        return false;
    }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0) {
        CloseHandle(file);
        *why = "its size could not be read";
        return false;
    }
    if (static_cast<unsigned long long>(size.QuadPart) > limit) {
        CloseHandle(file);
        char text[96];
        snprintf(text, sizeof(text), "the file is %llu bytes; the most allowed is %zu",
                 static_cast<unsigned long long>(size.QuadPart), limit);
        *why = text;
        return false;
    }
    out->assign(static_cast<size_t>(size.QuadPart), 0);
    size_t done = 0;
    bool ok = true;
    while (done < out->size()) {
        DWORD got = 0;
        const DWORD ask = static_cast<DWORD>(std::min<size_t>(out->size() - done, 1u << 20));
        if (!ReadFile(file, out->data() + done, ask, &got, nullptr) || got == 0) {
            ok = false;
            break;
        }
        done += got;
    }
    CloseHandle(file);
    if (!ok) *why = "the file could not be read to its end";
    return ok;
}

std::string LastComponent(const std::wstring& folder) {
    size_t end = folder.size();
    while (end > 0 && (folder[end - 1] == L'\\' || folder[end - 1] == L'/')) --end;
    size_t begin = end;
    while (begin > 0 && folder[begin - 1] != L'\\' && folder[begin - 1] != L'/') --begin;
    return Narrow(folder.substr(begin, end - begin));
}

// Decodes one picture into straight-alpha RGBA. False (and a message) when it cannot be used.
bool DecodePicture(const std::vector<uint8_t>& bytes, const std::string& name, size_t* pixelBytesUsed, Picture* out,
                   std::vector<SkinMessage>* messages) {
    int w = 0, h = 0, components = 0;
    if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &components)) {
        const char* reason = stbi_failure_reason();
        Say(messages, true, "%s is not a PNG picture the meters can read (%s). Save it again as an ordinary PNG.",
            name.c_str(), reason ? reason : "unknown reason");
        return false;
    }
    if (w < 1 || h < 1 || w > kMaxPictureSide || h > kMaxPictureSide) {
        Say(messages, true, "%s is %dx%d pixels; a picture may be at most %dx%d.", name.c_str(), w, h, kMaxPictureSide,
            kMaxPictureSide);
        return false;
    }
    const size_t need = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    if (*pixelBytesUsed + need > kMaxSkinPixelBytes) {
        Say(messages, true, "the pictures of this skin together are larger than the %zu MB a skin may use; %s would be the "
            "one past it. Make the pictures smaller.", kMaxSkinPixelBytes / (1024 * 1024), name.c_str());
        return false;
    }
    int outW = 0, outH = 0, outComponents = 0;
    unsigned char* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &outW, &outH, &outComponents, 4);
    if (!pixels || outW != w || outH != h) {
        const char* reason = stbi_failure_reason();
        if (pixels) stbi_image_free(pixels);
        Say(messages, true, "%s could not be decoded (%s).", name.c_str(), reason ? reason : "unknown reason");
        return false;
    }
    out->file = name;
    out->width = w;
    out->height = h;
    out->rgba.assign(pixels, pixels + need);
    stbi_image_free(pixels);
    *pixelBytesUsed += need;
    return true;
}

}  // namespace

bool LoadSkinFolder(const std::wstring& folder, LoadedSkin* out, std::vector<SkinMessage>* messages) {
    std::wstring base = folder;
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();

    std::vector<uint8_t> ini;
    std::string why;
    if (!ReadWholeFile(base + L"\\skin.ini", kMaxSkinIniBytes, &ini, &why)) {
        Say(messages, true, "skin.ini: %s. A skin is a folder with a skin.ini and its pictures.", why.c_str());
        return false;
    }
    LoadedSkin skin;
    const std::string folderName = LastComponent(base);
    if (!ParseSkinText(reinterpret_cast<const char*>(ini.data()), ini.size(), folderName, &skin.def, messages)) {
        return false;
    }

    // Every picture the elements name, once each, in the order they are first named.
    size_t pixelBytes = 0;
    bool ok = true;
    auto indexOf = [&](const std::string& name, const std::string& elementId, bool* failed) -> int {
        for (size_t i = 0; i < skin.pictures.size(); ++i) {
            if (skin.pictures[i].file == name) return static_cast<int>(i);
        }
        std::vector<uint8_t> bytes;
        std::string reason;
        if (!ReadWholeFile(base + L"\\" + Widen(name), kMaxPictureFileBytes, &bytes, &reason)) {
            Say(messages, true, "%s (named by [element.%s]): %s.", name.c_str(), elementId.c_str(), reason.c_str());
            *failed = true;
            return -1;
        }
        Picture picture;
        if (!DecodePicture(bytes, name, &pixelBytes, &picture, messages)) {
            *failed = true;
            return -1;
        }
        skin.pictures.push_back(std::move(picture));
        return static_cast<int>(skin.pictures.size()) - 1;
    };
    for (SkinElement& e : skin.def.elements) {
        bool failed = false;
        if (!e.picture.empty()) e.pictureIndex = indexOf(e.picture, e.id, &failed);
        if (!failed && !e.needle.empty()) e.needleIndex = indexOf(e.needle, e.id, &failed);
        if (!failed && !e.pictureAlt.empty()) e.pictureAltIndex = indexOf(e.pictureAlt, e.id, &failed);
        if (!failed && !e.pictureExtra.empty()) e.pictureExtraIndex = indexOf(e.pictureExtra, e.id, &failed);
        if (failed) ok = false;
    }
    if (!ok) return false;

    // The pictures and the settings against each other, and the defaults the drawing needs.
    for (SkinElement& e : skin.def.elements) {
        const Picture* art = e.pictureIndex >= 0 ? &skin.pictures[static_cast<size_t>(e.pictureIndex)] : nullptr;
        float width = 0.0f, height = 0.0f;   // the element's size on the skin, for the "sticks out" note
        switch (e.type) {
            case ElementType::Image:
            case ElementType::Bar:
                width = static_cast<float>(art->width);
                height = static_cast<float>(art->height);
                break;
            case ElementType::Dial: {
                const Picture& needle = skin.pictures[static_cast<size_t>(e.needleIndex)];
                if (!e.hasPivot) {
                    e.pivotX = needle.width * 0.5f;
                    e.pivotY = needle.height * 0.5f;
                    e.hasPivot = true;
                } else if (e.pivotX < 0.0f || e.pivotY < 0.0f || e.pivotX > needle.width || e.pivotY > needle.height) {
                    Say(messages, true, "[element.%s]: pivot=%g,%g is outside the needle picture %s, which is %dx%d pixels. "
                        "The pivot is the point of the needle that stays still, counted from its top-left corner.",
                        e.id.c_str(), e.pivotX, e.pivotY, e.needle.c_str(), needle.width, needle.height);
                    ok = false;
                }
                if (art) {
                    if (!e.hasCentre) {
                        e.centreX = e.x + art->width * 0.5f;
                        e.centreY = e.y + art->height * 0.5f;
                        e.hasCentre = true;
                    }
                    width = static_cast<float>(art->width);
                    height = static_cast<float>(art->height);
                }
                break;
            }
            case ElementType::Digits: {
                const int cells = e.cellWidth > 0 ? art->width / e.cellWidth : 0;
                if (e.decimals > 0 && cells != 11) {
                    Say(messages, true, "[element.%s]: with decimals=%d the atlas %s needs 11 cells (the digits 0 to 9, then a decimal point) of cell=%dx%d; it is %d "
                        "pixels wide.", e.id.c_str(), e.decimals, e.picture.c_str(), e.cellWidth, e.cellHeight, art->width);
                    ok = false;
                } else if (e.cellWidth <= 0 || art->width % e.cellWidth != 0 || (e.decimals == 0 && cells != 10 && cells != 12 && cells != 14)) {
                    Say(messages, true, "[element.%s]: the atlas %s is %d pixels wide, which is not 10, 12 or 14 digits of "
                        "cell=%dx%d. The atlas is one row: 0 to 9, and for the gear also N and R, then D and V, after them.",
                        e.id.c_str(), e.picture.c_str(), art->width, e.cellWidth, e.cellHeight);
                    ok = false;
                } else if (art->height < e.cellHeight) {
                    Say(messages, true, "[element.%s]: the atlas %s is only %d pixels high, less than the cell height %d.",
                        e.id.c_str(), e.picture.c_str(), art->height, e.cellHeight);
                    ok = false;
                } else if (e.source == Source::Gear && cells != 12 && cells != 14) {
                    Say(messages, true, "[element.%s]: showing the gear needs 12 cells in the atlas (0 to 9, then N, then R), or 14 with D "
                        "and V (a car with one forward gear, a car with a variable gearbox) after them; "
                        "%s has %d.", e.id.c_str(), e.picture.c_str(), cells);
                    ok = false;
                }
                width = e.digits * static_cast<float>(e.cellWidth) + (e.digits - 1) * e.spacing;
                height = static_cast<float>(e.cellHeight);
                break;
            }
            case ElementType::Tyres:
                width = e.tyresRow ? 4.0f * e.cellWidth + 3.0f * e.spacingX : 2.0f * e.cellWidth + e.spacingX;
                height = e.tyresRow ? static_cast<float>(e.cellHeight) : 2.0f * e.cellHeight + e.spacingY;
                break;
            case ElementType::GDot:
                break;   // a ring and a dot drawn by the mod; it has no picture and no top-left to measure from
            case ElementType::Scale: {
                const int atlasCells = (e.source == Source::Boost || e.source == Source::Boost2) ? 11 : 10;
                if (e.cellWidth <= 0 || art->width != e.cellWidth * atlasCells) {
                    Say(messages, true, "[element.%s]: the atlas %s is %d pixels wide, which is not %d cells (the digits 0 to 9%s) of cell=%dx%d.",
                        e.id.c_str(), e.picture.c_str(), art->width, atlasCells, atlasCells == 11 ? ", then a decimal point" : "", e.cellWidth, e.cellHeight);
                    ok = false;
                } else if (art->height < e.cellHeight) {
                    Say(messages, true, "[element.%s]: the atlas %s is only %d pixels high, less than the cell height %d.",
                        e.id.c_str(), e.picture.c_str(), art->height, e.cellHeight);
                    ok = false;
                }
                if (!e.hasCentre) {
                    e.centreX = e.x + e.size * 0.5f;
                    e.centreY = e.y + e.size * 0.5f;
                    e.hasCentre = true;
                }
                width = static_cast<float>(e.size);
                height = static_cast<float>(e.size);
                break;
            }
            case ElementType::Zone:
                break;   // an arc; its picture, when it has one, is drawn inside the arc's sector and may be any size
            case ElementType::Arc:
                break;   // drawn by the mod round its centre; no picture, no top-left
        }
        // A face-less dial and a zone have no top-left to measure from.
        const bool measurable = !(e.type == ElementType::Dial && e.pictureIndex < 0) && e.type != ElementType::Zone && e.type != ElementType::GDot && e.type != ElementType::Arc;
        const float left = e.x;
        const float top = e.y;
        if (ok && measurable &&
            (left < 0.0f || top < 0.0f || left + width > skin.def.width || top + height > skin.def.height)) {
            Say(messages, false, "[element.%s] reaches outside the skin's area (%dx%d): it covers %g,%g to %g,%g. It will be "
                "drawn, but part of it may be cut off or lie outside the skin.", e.id.c_str(), skin.def.width,
                skin.def.height, left, top, left + width, top + height);
        }
    }
    if (!ok) return false;
    *out = std::move(skin);
    return true;
}

std::vector<std::wstring> ListSkinFolders(const std::wstring& root) {
    std::vector<std::wstring> names;
    std::wstring base = root;
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    WIN32_FIND_DATAW data;
    const HANDLE find = FindFirstFileW((base + L"\\*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return names;
    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
        const DWORD attributes = GetFileAttributesW((base + L"\\" + data.cFileName + L"\\skin.ini").c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            names.push_back(data.cFileName);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace meters
