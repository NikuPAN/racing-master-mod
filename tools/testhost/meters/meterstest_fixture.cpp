// meterstest.exe --write-test-skin <folder> good|bad: writes the pixel test skin (test_skin.h) or a skin
// with mistakes in it, for the host runs 49-52 of the suite.
#include "meterstest.h"

#include "test_skin.h"

#include <windows.h>

namespace mtr {

namespace {

bool WriteFile8(const std::wstring& path, const std::string& bytes) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr) && wrote == bytes.size();
    CloseHandle(file);
    return ok;
}

}  // namespace

int WriteTestSkin(const std::wstring& folder, bool bad) {
    CreateDirectoryW(folder.c_str(), nullptr);
    using namespace testskin;
    bool ok = true;
    if (bad) {
        // Three kinds of mistake at once: a size that is not a size, an element of no known type, and a dial
        // without its needle. The mod must say all three and draw nothing.
        ok = WriteFile8(folder + L"\\skin.ini",
                        "[skin]\nname=Broken\nsize=big\n\n[element.a]\ntype=gauge\n\n[element.b]\ntype=dial\nsource=speed\n");
        return ok ? 0 : 1;
    }
    std::string ini;
    ini += "[skin]\nname=Pixel test\nsize=400x300\n\n";
    ini += "[element.bg]\ntype=image\npicture=bg.png\nat=0,0\n\n";
    ini += "[element.dial]\ntype=dial\nsource=speed\nface=face.png\nat=0,0\nneedle=needle.png\npivot=4,90\n"
           "centre=100,100\nmax_value=240\nmin_angle=-120\nmax_angle=120\n\n";
    ini += "[element.tacho]\ntype=bar\nsource=rpm\npicture=tacho.png\nat=0,250\n\n";
    ini += "[element.vbar]\ntype=bar\nsource=speed\npicture=vbar.png\nat=360,150\nmax_value=240\ndirection=up\n\n";
    ini += "[element.speed]\ntype=digits\nsource=speed\natlas=digits.png\ncell=10x16\nat=220,10\ndigits=3\nspacing=2\n\n";
    ini += "[element.gear]\ntype=digits\nsource=gear\natlas=digits.png\ncell=10x16\nat=220,60\n\n";
    // A tachometer in real rpm (the rev limit is what the run writes under [meters]) and the zone at that limit.
    ini += "[element.rdial]\ntype=dial\nsource=rpm\nunit=rpm\nneedle=rneedle.png\npivot=3,40\ncentre=290,170\n"
           "max_value=9000\nmin_angle=-90\nmax_angle=90\n\n";
    ini += "[element.rzone]\ntype=zone\nsource=rpm\nunit=rpm\ncentre=290,170\nradius=60\nthickness=10\n"
           "max_value=9000\nmin_angle=-90\nmax_angle=90\ncolour=00FFFF\nzone_width=1000\n";
    ok = ok && WriteFile8(folder + L"\\skin.ini", ini);
    ok = ok && WriteFile8(folder + L"\\bg.png", MakePng(kWidth, kHeight, Solid(kWidth, kHeight, kBgR, kBgG, kBgB, 255)));
    ok = ok && WriteFile8(folder + L"\\face.png", MakePng(kFaceSize, kFaceSize, Solid(kFaceSize, kFaceSize, kFaceR, kFaceG, kFaceB, 255)));
    ok = ok && WriteFile8(folder + L"\\needle.png",
                          MakePng(kNeedleWidth, kNeedleLength, Solid(kNeedleWidth, kNeedleLength, kNeedleR, kNeedleG, kNeedleB, 255)));
    ok = ok && WriteFile8(folder + L"\\rneedle.png",
                          MakePng(kRNeedleWidth, kRNeedleLength, Solid(kRNeedleWidth, kRNeedleLength, kRNeedleR, kRNeedleG, kRNeedleB, 255)));
    // The bars: one colour, with a strip of another where the bar starts (see test_skin.h).
    std::vector<uint8_t> tacho = Solid(kTachoWidth, kTachoHeight, kTachoR, kTachoG, kTachoB, 255);
    for (int y = 0; y < kTachoHeight; ++y) {
        for (int x = 0; x < kStrip; ++x) {
            uint8_t* p = &tacho[(static_cast<size_t>(y) * kTachoWidth + x) * 4];
            p[0] = kTachoStripR;
            p[1] = kTachoStripG;
            p[2] = kTachoStripB;
        }
    }
    ok = ok && WriteFile8(folder + L"\\tacho.png", MakePng(kTachoWidth, kTachoHeight, tacho));
    std::vector<uint8_t> vbar = Solid(kVBarWidth, kVBarHeight, kVBarR, kVBarG, kVBarB, 255);
    for (int y = kVBarHeight - kStrip; y < kVBarHeight; ++y) {
        for (int x = 0; x < kVBarWidth; ++x) {
            uint8_t* p = &vbar[(static_cast<size_t>(y) * kVBarWidth + x) * 4];
            p[0] = kVBarStripR;
            p[1] = kVBarStripG;
            p[2] = kVBarStripB;
        }
    }
    ok = ok && WriteFile8(folder + L"\\vbar.png", MakePng(kVBarWidth, kVBarHeight, vbar));
    // The atlas: twelve cells of one flat colour each.
    const int atlasWidth = 12 * kCellWidth;
    std::vector<uint8_t> atlas(static_cast<size_t>(atlasWidth) * kCellHeight * 4);
    for (int y = 0; y < kCellHeight; ++y) {
        for (int x = 0; x < atlasWidth; ++x) {
            int r, g, b;
            DigitColour(x / kCellWidth, &r, &g, &b);
            uint8_t* p = &atlas[(static_cast<size_t>(y) * atlasWidth + x) * 4];
            p[0] = static_cast<uint8_t>(r);
            p[1] = static_cast<uint8_t>(g);
            p[2] = static_cast<uint8_t>(b);
            p[3] = 255;
        }
    }
    ok = ok && WriteFile8(folder + L"\\digits.png", MakePng(atlasWidth, kCellHeight, atlas));
    return ok ? 0 : 1;
}

}  // namespace mtr
