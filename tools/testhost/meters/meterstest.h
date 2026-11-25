#pragma once

// meterstest.exe: silent tests for the meters mod's pure logic (src\meters). No window, no GPU, no
// game. tools\run-host-test.ps1 records every line: "PASS <name>" or "FAIL <name> -- <detail>".

namespace mtr {

// Pass or Fail by `ok`; returns `ok`. The detail (printf format) is only printed on failure.
bool Check(bool ok, const char* name, const char* format = "", ...);

// Prints "meterstest: N passed, M failed" and returns M.
int Summary();

// One function per area, each in its own meterstest_*.cpp.
void TestTelemetry();
void TestDemo();

}  // namespace mtr
