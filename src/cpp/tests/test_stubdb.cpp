// Unit tests: stub DB facts (from XCL data/stubdb.toml).

#include <cstdio>

#include "sb/stubdb.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Module defaults fail loudly (never fake S_OK).
  CHECK(sb::stubdb::module_default("xgameruntime.dll").value_or("") == "E_NOTIMPL");
  CHECK(sb::stubdb::module_default("D3D12_XS.DLL").value_or("") == "E_NOTIMPL");
  CHECK(!sb::stubdb::module_default("kernel32.dll").has_value());

  // Ordinals: GameInput #1, XAudio2 #1-10, d3d12_x set.
  CHECK(sb::stubdb::ordinal_name("gameinput.dll", 1).value_or("") == "GameInputCreate");
  CHECK(!sb::stubdb::ordinal_name("gameinput.dll", 2).has_value());
  CHECK(sb::stubdb::ordinal_name("xaudio2_9.dll", 5).value_or("") == "X3DAudioCalculate");
  CHECK(sb::stubdb::ordinal_name("XAUDIO2_9.DLL", 10).value_or("") ==
        "XAudio2CreateWithSharedContexts");
  CHECK(sb::stubdb::ordinal_name("d3d12_x.dll", 7).value_or("") == "D3D12CreateDevice");
  CHECK(sb::stubdb::ordinal_name("d3d12_x.dll", 18).value_or("") == "DXGIXPresentArray");
  CHECK(!sb::stubdb::ordinal_name("d3d12_x.dll", 8).has_value());

  // GDK function defaults.
  CHECK(sb::stubdb::function_default("", "XblInitialize").value_or("") == "E_NOTIMPL");
  CHECK(sb::stubdb::function_default("", "XGameUiShowMessageDialogAsync").value_or("") ==
        "E_ABORT");
  CHECK(!sb::stubdb::function_default("", "CreateWindowExW").has_value());

  std::printf("test_stubdb: PASS\n");
  return 0;
}
