#pragma once
// Stub database facts (portable lookup, no behavior).
//
// Facts from the fetched XCL code (scratch/code/xcl/crates/xcl/data/stubdb.toml):
//   [module_defaults]: xgameruntime/d3d12_xs/d3d12_x/xg_xs/acphal/xapu/chad/
//     xcrdapi/xg_x/gameinput default to E_NOTIMPL (a fake S_OK would leave
//     the title's out-pointer untouched; loud failure is safer).
//   [ordinals."gameinput.dll"]: 1 = GameInputCreate (console imports #1;
//     XDefiant does the same).
//   [ordinals."xaudio2_9.dll"]: 1 XAudio2Create, 2 CreateAudioReverb,
//     3 CreateAudioVolumeMeter, 4 CreateFX, 5 X3DAudioCalculate,
//     6 X3DAudioInitialize, 7 CreateAudioReverbV2_8, 8 XAudio2CreateV2_9,
//     9 XAudio2CreateWithVersionInfo, 10 XAudio2CreateWithSharedContexts
//     (from the system DLL; Bink imports #1; assumed same on console).
//   [ordinals."d3d12_x.dll"]: 7 D3D12CreateDevice, 9 D3D12GetDebugInterface,
//     10 D3D12SerializeRootSignature, 11 D3D12XboxSetProcessDebugFlags,
//     16 D3DMapEsramMemory, 18 DXGIXPresentArray, 20 DXGIXSetVLineNotification
//     (Xbox One D3D12.X export facts via WinDurango reference).
//   [functions]: "*!XblInitialize/HCInitialize/XNetworking.../XGameUi..."
//     GDK HRESULT stubs; XGameUi dialogs -> E_ABORT.
// Ordinal numbers and default strings are facts; resolution policy lives in
// sb_hle's Router (this library only answers "what does the DB say?").

#include <cstdint>
#include <optional>
#include <string>

namespace sb::stubdb {

// E_NOTIMPL-style module default, or nullopt when the module has none.
[[nodiscard]] std::optional<std::string> module_default(const std::string& module);
// Ordinal -> export name for the attested DLLs (case-insensitive module).
[[nodiscard]] std::optional<std::string> ordinal_name(const std::string& module,
                                                       std::uint32_t ordinal);
// Well-known GDK function defaults ("*!Name" or exact); E_* strings.
[[nodiscard]] std::optional<std::string> function_default(const std::string& module,
                                                           const std::string& function);

}  // namespace sb::stubdb
