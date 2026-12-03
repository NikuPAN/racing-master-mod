#pragma once

// meterstest.exe: silent tests for the meters mod's pure logic (src\meters). No window, no GPU, no
// game. tools\run-host-test.ps1 records every line: "PASS <name>" or "FAIL <name> -- <detail>".

#include <cstdint>
#include <string>
#include <vector>

namespace mtr {

// Pass or Fail by `ok`; returns `ok`. The detail (printf format) is only printed on failure.
bool Check(bool ok, const char* name, const char* format = "", ...);

// Prints "meterstest: N passed, M failed" and returns M.
int Summary();

// One function per area, each in its own meterstest_*.cpp.
void TestTelemetry();
void TestDemo();
void TestScale();
void TestPro();
void TestPush();
void TestSkinParse();
void TestSkinLoad();
void TestCarDecode();
void TestGameMemory();

// meterstest_fixture.cpp: writes the pixel test skin (test_skin.h) or a broken one into `folder`. 0 = written.
int WriteTestSkin(const std::wstring& folder, bool bad);

// ---- helpers (meterstest_png.cpp) ----
// A PNG file of `rgba` (width * height * 4 bytes, straight alpha), written with stored (uncompressed)
// deflate blocks: no encoder library needed, and any PNG reader can open it.
std::string MakePng(int width, int height, const std::vector<uint8_t>& rgba);
// One colour over the whole picture.
std::vector<uint8_t> Solid(int width, int height, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

}  // namespace mtr
