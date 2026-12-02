// A skin folder on disk (src\meters\skin_load.cpp): files, pictures, and the checks between them.
#include "meterstest.h"

#include "meters/skin.h"
#include "meters/skin_switch.h"

#include <windows.h>

#include <cstdio>

namespace mtr {

namespace {

using meters::LoadedSkin;
using meters::SkinMessage;

std::wstring Widen(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &wide[0], n);
    return wide;
}

// A fresh folder under the temp folder for this run; removed with everything in it at the end.
class Work {
public:
    Work() {
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        wchar_t name[96];
        swprintf(name, 96, L"rmm-meterstest-%lu-%llu", GetCurrentProcessId(), static_cast<unsigned long long>(GetTickCount64()));
        root_ = std::wstring(temp) + name;
        CreateDirectoryW(root_.c_str(), nullptr);
    }
    ~Work() { Remove(root_); }
    const std::wstring& Root() const { return root_; }
    // <root>\<name>, created.
    std::wstring Folder(const std::wstring& name) {
        const std::wstring path = root_ + L"\\" + name;
        CreateDirectoryW(path.c_str(), nullptr);
        return path;
    }
    static bool Write(const std::wstring& path, const std::string& bytes) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD wrote = 0;
        const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr) && wrote == bytes.size();
        CloseHandle(file);
        return ok;
    }

private:
    static void Remove(const std::wstring& dir) {
        WIN32_FIND_DATAW data;
        const HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
                const std::wstring path = dir + L"\\" + data.cFileName;
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) Remove(path);
                else DeleteFileW(path.c_str());
            } while (FindNextFileW(find, &data));
            FindClose(find);
        }
        RemoveDirectoryW(dir.c_str());
    }
    std::wstring root_;
};

struct Loaded {
    bool ok = false;
    LoadedSkin skin;
    std::vector<SkinMessage> messages;
};

Loaded Load(const std::wstring& folder) {
    Loaded l;
    l.ok = meters::LoadSkinFolder(folder, &l.skin, &l.messages);
    return l;
}

bool Says(const Loaded& l, const char* part, int fatal = -1) {
    for (const SkinMessage& m : l.messages) {
        if (m.text.find(part) != std::string::npos && (fatal < 0 || m.fatal == (fatal != 0))) return true;
    }
    return false;
}

std::string Dump(const Loaded& l) {
    return meters::JoinMessages(l.messages);
}

void Put(const std::wstring& folder, const std::string& file, const std::string& bytes) {
    Work::Write(folder + L"\\" + Widen(file), bytes);
}

const char* const kHead = "[skin]\nname=Test\nsize=200x120\n";

}  // namespace

void TestSkinLoad() {
    Work work;

    // A whole skin: a dial with a face and a needle, an atlas for speed and gear, a bar, an image.
    {
        const std::wstring dir = work.Folder(L"night");
        std::string ini = kHead;
        ini += "[element.dial]\ntype=dial\nsource=speed\nface=face.png\nat=10,10\nneedle=needle.png\n"
               "min_angle=-120\nmax_angle=120\nmax_value=240\n"
               "[element.numbers]\ntype=digits\nsource=speed\natlas=atlas12.png\ncell=8x12\nat=100,10\n"
               "[element.gear]\ntype=digits\nsource=gear\natlas=atlas12.png\ncell=8x12\nat=100,40\n"
               "[element.bar]\ntype=bar\nsource=rpm\npicture=bar.png\nat=10,100\n";
        Put(dir, "skin.ini", ini);
        Put(dir, "face.png", MakePng(80, 80, Solid(80, 80, 10, 20, 30, 255)));
        Put(dir, "needle.png", MakePng(6, 36, Solid(6, 36, 200, 100, 50, 128)));   // half transparent
        Put(dir, "atlas12.png", MakePng(96, 12, Solid(96, 12, 255, 255, 255, 255)));
        Put(dir, "bar.png", MakePng(60, 8, Solid(60, 8, 255, 0, 0, 255)));
        const Loaded l = Load(dir);
        Check(l.ok && l.skin.def.elements.size() == 4 && l.skin.pictures.size() == 4, "skin load: a whole skin loads, each picture once",
              "ok=%d pictures=%zu\n%s", l.ok, l.skin.pictures.size(), Dump(l).c_str());
        if (l.ok && l.skin.def.elements.size() == 4) {
            const meters::SkinElement& d = l.skin.def.elements[0];
            Check(d.pictureIndex >= 0 && d.needleIndex >= 0 && l.skin.pictures[d.pictureIndex].file == "face.png" &&
                      l.skin.pictures[d.needleIndex].file == "needle.png",
                  "skin load: the pictures an element names are found by index");
            Check(d.hasPivot && d.pivotX == 3.0f && d.pivotY == 18.0f,
                  "skin load: a needle without a pivot turns on the middle of its picture", "pivot %g,%g", d.pivotX, d.pivotY);
            Check(d.hasCentre && d.centreX == 50.0f && d.centreY == 50.0f,
                  "skin load: a dial without a centre turns on the middle of its face", "centre %g,%g", d.centreX, d.centreY);
            const meters::Picture& needle = l.skin.pictures[d.needleIndex];
            Check(needle.width == 6 && needle.height == 36 && needle.rgba.size() == 6 * 36 * 4 && needle.rgba[0] == 200 &&
                      needle.rgba[1] == 100 && needle.rgba[2] == 50 && needle.rgba[3] == 128,
                  "skin load: pixels come back exactly, with the alpha kept straight (not multiplied in)");
            Check(l.skin.def.elements[1].pictureIndex == l.skin.def.elements[2].pictureIndex,
                  "skin load: two elements naming one atlas share one picture");
        }
        Check(l.messages.empty(), "skin load: a clean skin says nothing", "%s", Dump(l).c_str());
    }

    // What can be wrong with the folder itself.
    {
        const Loaded nothing = Load(work.Folder(L"empty"));
        Check(!nothing.ok && Says(nothing, "skin.ini: the file is not there", 1) && Says(nothing, "A skin is a folder"),
              "skin load: a folder without skin.ini says so", "%s", Dump(nothing).c_str());
        const Loaded missingFolder = Load(work.Root() + L"\\no-such-folder");
        Check(!missingFolder.ok && Says(missingFolder, "the file is not there"), "skin load: a folder that does not exist says so");

        const std::wstring dir = work.Folder(L"missing-picture");
        Put(dir, "skin.ini", std::string(kHead) + "[element.logo]\ntype=image\npicture=logo.png\nat=0,0\n");
        const Loaded missing = Load(dir);
        Check(!missing.ok && Says(missing, "logo.png (named by [element.logo]): the file is not there", 1),
              "skin load: a picture that is not in the folder is named with the element that wants it", "%s", Dump(missing).c_str());

        const std::wstring bad = work.Folder(L"not-a-png");
        Put(bad, "skin.ini", std::string(kHead) + "[element.logo]\ntype=image\npicture=logo.png\nat=0,0\n");
        Put(bad, "logo.png", "this is not a picture at all, only text");
        const Loaded notPng = Load(bad);
        Check(!notPng.ok && Says(notPng, "logo.png is not a PNG picture the meters can read") && Says(notPng, "ordinary PNG"),
              "skin load: a file that is not a PNG is refused with advice", "%s", Dump(notPng).c_str());

        const std::wstring cut = work.Folder(L"cut-png");
        Put(cut, "skin.ini", std::string(kHead) + "[element.logo]\ntype=image\npicture=logo.png\nat=0,0\n");
        std::string png = MakePng(40, 40, Solid(40, 40, 1, 2, 3, 255));
        png.resize(png.size() / 2);
        Put(cut, "logo.png", png);
        const Loaded truncated = Load(cut);
        Check(!truncated.ok && Says(truncated, "logo.png", 1), "skin load: a PNG cut short is refused, not drawn half", "%s",
              Dump(truncated).c_str());

        const std::wstring wide = work.Folder(L"too-wide");
        Put(wide, "skin.ini", std::string(kHead) + "[element.logo]\ntype=image\npicture=logo.png\nat=0,0\n");
        Put(wide, "logo.png", MakePng(4097, 1, Solid(4097, 1, 1, 2, 3, 255)));
        const Loaded tooWide = Load(wide);
        Check(!tooWide.ok && Says(tooWide, "logo.png is 4097x1 pixels; a picture may be at most 4096x4096"),
              "skin load: a picture wider than 4096 pixels is refused with its size", "%s", Dump(tooWide).c_str());

        // The pictures together are over the memory a skin may use: five of 4000x1000 (16 MB each as RGBA) leave the
        // fifth past 64 MB.
        const std::wstring heavy = work.Folder(L"heavy");
        std::string ini = kHead;
        for (int i = 0; i < 5; ++i) {
            char section[200];
            snprintf(section, sizeof(section), "[element.p%d]\ntype=image\npicture=p%d.png\nat=0,0\n", i, i);
            ini += section;
            char name[32];
            snprintf(name, sizeof(name), "p%d.png", i);
            Put(heavy, name, MakePng(4000, 1000, Solid(4000, 1000, static_cast<uint8_t>(i), 0, 0, 255)));
        }
        Put(heavy, "skin.ini", ini);
        const Loaded over = Load(heavy);
        Check(!over.ok && Says(over, "together are larger than the 64 MB a skin may use"),
              "skin load: pictures that together use more than 64 MB are refused", "%s", Dump(over).c_str());
    }

    // Checks between the settings and the pictures.
    {
        const std::wstring dir = work.Folder(L"pivot");
        Put(dir, "skin.ini", std::string(kHead) + "[element.d]\ntype=dial\nsource=rpm\nneedle=needle.png\ncentre=50,50\n"
                                                         "pivot=300,10\nmin_angle=0\nmax_angle=90\n");
        Put(dir, "needle.png", MakePng(6, 36, Solid(6, 36, 1, 1, 1, 255)));
        const Loaded l = Load(dir);
        Check(!l.ok && Says(l, "pivot=300,10 is outside the needle picture needle.png, which is 6x36 pixels", 1),
              "skin load: a pivot outside the needle's picture names both", "%s", Dump(l).c_str());

        const std::wstring atlasDir = work.Folder(L"atlas");
        Put(atlasDir, "skin.ini", std::string(kHead) + "[element.n]\ntype=digits\nsource=speed\natlas=a.png\ncell=8x12\nat=0,0\n");
        Put(atlasDir, "a.png", MakePng(85, 12, Solid(85, 12, 1, 1, 1, 255)));
        const Loaded odd = Load(atlasDir);
        Check(!odd.ok && Says(odd, "the atlas a.png is 85 pixels wide, which is not 10, 12 or 14 digits of cell=8x12"),
              "skin load: an atlas that is not a whole number of cells is refused", "%s", Dump(odd).c_str());

        const std::wstring shortDir = work.Folder(L"atlas-short");
        Put(shortDir, "skin.ini", std::string(kHead) + "[element.n]\ntype=digits\nsource=speed\natlas=a.png\ncell=8x12\nat=0,0\n");
        Put(shortDir, "a.png", MakePng(80, 10, Solid(80, 10, 1, 1, 1, 255)));
        const Loaded flat = Load(shortDir);
        Check(!flat.ok && Says(flat, "only 10 pixels high"), "skin load: an atlas lower than its cells is refused");

        const std::wstring gearDir = work.Folder(L"atlas-gear");
        Put(gearDir, "skin.ini", std::string(kHead) + "[element.g]\ntype=digits\nsource=gear\natlas=a.png\ncell=8x12\nat=0,0\n");
        Put(gearDir, "a.png", MakePng(80, 12, Solid(80, 12, 1, 1, 1, 255)));
        const Loaded gear10 = Load(gearDir);
        Check(!gear10.ok && Says(gear10, "showing the gear needs 12 cells") && Says(gear10, "then N, then R"),
              "skin load: the gear needs the N and R cells, and the message says where they go");
        Put(gearDir, "a.png", MakePng(96, 12, Solid(96, 12, 1, 1, 1, 255)));
        Check(Load(gearDir).ok, "skin load: a gear atlas of 12 cells loads");
        Put(gearDir, "a.png", MakePng(112, 12, Solid(112, 12, 1, 1, 1, 255)));
        Check(Load(gearDir).ok, "skin load: a gear atlas of 14 cells (D and V after N and R) loads");

        const std::wstring outDir = work.Folder(L"outside");
        Put(outDir, "skin.ini", std::string(kHead) + "[element.logo]\ntype=image\npicture=logo.png\nat=150,100\n");
        Put(outDir, "logo.png", MakePng(100, 50, Solid(100, 50, 1, 1, 1, 255)));
        const Loaded sticks = Load(outDir);
        Check(sticks.ok && Says(sticks, "[element.logo] reaches outside the skin's area (200x120): it covers 150,100 to 250,150", 0),
              "skin load: an element that sticks out of the skin is a note with its numbers, and the skin loads", "%s",
              Dump(sticks).c_str());

        // A zone is an arc with no picture: a skin of nothing else loads, with no picture and no note.
        const std::wstring zoneDir = work.Folder(L"zone-only");
        Put(zoneDir, "skin.ini", std::string(kHead) + "[element.z]\ntype=zone\nsource=rpm\nunit=rpm\ncentre=100,60\nradius=50\n"
                                                      "thickness=6\nmax_value=9000\nmin_angle=-135\nmax_angle=135\n");
        const Loaded zoneOnly = Load(zoneDir);
        Check(zoneOnly.ok && zoneOnly.skin.pictures.empty() && zoneOnly.skin.def.elements.size() == 1 && zoneOnly.messages.empty(),
              "skin load: a zone needs no picture; a skin of one zone loads without a note", "ok=%d %s", zoneOnly.ok,
              Dump(zoneOnly).c_str());
    }

    // A skin whose files have Chinese names, and the list of skins.
    {
        const std::wstring dir = work.Folder(L"測試盤");   // 測試盤
        Put(dir, "skin.ini", std::string("\xEF\xBB\xBF") + "[skin]\nsize=100x100\n[element.logo]\ntype=image\n"
                                   "picture=\xE6\xB8\xAC\xE8\xA9\xA6.png\nat=0,0\n");
        Put(dir, "\xE6\xB8\xAC\xE8\xA9\xA6.png", MakePng(20, 20, Solid(20, 20, 9, 9, 9, 255)));
        const Loaded l = Load(dir);
        Check(l.ok && l.skin.pictures.size() == 1 && l.skin.def.name == "\xE6\xB8\xAC\xE8\xA9\xA6\xE7\x9B\xA4",
              "skin load: Chinese folder and picture names work, and the folder names an unnamed skin", "%s name=%s", Dump(l).c_str(),
              l.skin.def.name.c_str());

        const std::vector<std::wstring> names = meters::ListSkinFolders(work.Root());
        // Folders above with a skin.ini: night, missing-picture, not-a-png, cut-png, too-wide, heavy, pivot, atlas,
        // atlas-short, atlas-gear, outside, zone-only, and the Chinese one. "empty" has none.
        bool hasNight = false, hasEmpty = false, hasChinese = false, sorted = true;
        for (size_t i = 0; i < names.size(); ++i) {
            hasNight = hasNight || names[i] == L"night";
            hasEmpty = hasEmpty || names[i] == L"empty";
            hasChinese = hasChinese || names[i] == L"測試盤";
            if (i > 0 && !(names[i - 1] < names[i])) sorted = false;
        }
        Check(names.size() == 13 && hasNight && hasChinese && !hasEmpty && sorted,
              "skin list: the folders with a skin.ini are listed, sorted; a folder without one is not", "%zu names", names.size());
        Check(meters::ListSkinFolders(work.Root() + L"\\none").empty(), "skin list: a root that does not exist lists nothing");

        // The hotkey's choice: the next folder, wrapping round; the first for a name not in the list; nothing for an empty list; letter case ignored.
        const std::vector<std::wstring> two = {L"normal", L"pro"};
        Check(meters::NextSkinName(two, L"normal") == L"pro" && meters::NextSkinName(two, L"pro") == L"normal" && meters::NextSkinName(two, L"PRO") == L"normal" &&
                  meters::NextSkinName(two, L"gone") == L"normal" && meters::NextSkinName(std::vector<std::wstring>(), L"normal").empty(),
              "skin switch: the hotkey goes to the next skin, wraps round, starts at the first for an unknown name and does nothing for an empty folder");
    }
}

}  // namespace mtr
