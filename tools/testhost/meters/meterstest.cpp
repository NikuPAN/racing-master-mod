// meterstest.exe: silent tests for the meters mod (src\meters), run by tools\run-host-test.ps1.
//
// Usage:  meterstest.exe
//
// Links the same objects that go into version.dll (src\meters) and nothing else of the mod but the
// log. Prints one line per check and a total line: "meterstest: N passed, M failed". Exit code 0
// when nothing failed.
#include "meterstest.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include <windows.h>

namespace mtr {

namespace {
int g_passed = 0;
int g_failed = 0;
}  // namespace

bool Check(bool ok, const char* name, const char* format, ...) {
    if (ok) {
        ++g_passed;
        printf("PASS %s\n", name);
    } else {
        char detail[512] = "";
        if (format && format[0]) {
            va_list args;
            va_start(args, format);
            vsnprintf(detail, sizeof(detail), format, args);
            va_end(args);
        }
        ++g_failed;
        printf("FAIL %s%s%s\n", name, detail[0] ? " -- " : "", detail);
    }
    fflush(stdout);
    return ok;
}

int Summary() {
    // The total line proves the program ran to its end: a crash part-way would leave cases unseen.
    printf("meterstest: %d passed, %d failed\n", g_passed, g_failed);
    fflush(stdout);
    return g_failed;
}

}  // namespace mtr

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc >= 3 && strcmp(argv[1], "--write-test-skin") == 0) {
        // Fixture mode for the host runs of the suite: write a skin and stop.
        wchar_t folder[MAX_PATH];
        MultiByteToWideChar(CP_ACP, 0, argv[2], -1, folder, MAX_PATH);
        const bool bad = argc >= 4 && strcmp(argv[3], "bad") == 0;
        const int result = mtr::WriteTestSkin(folder, bad);
        printf("test skin (%s) %s\n", bad ? "bad" : "good", result == 0 ? "written" : "NOT written");
        return result;
    }
    mtr::TestTelemetry();
    mtr::TestDemo();
    mtr::TestScale();
    mtr::TestPro();
    mtr::TestPush();
    mtr::TestSkinParse();
    mtr::TestSkinLoad();
    mtr::TestCarDecode();
    mtr::TestGameMemory();
    return mtr::Summary() == 0 ? 0 : 1;
}
