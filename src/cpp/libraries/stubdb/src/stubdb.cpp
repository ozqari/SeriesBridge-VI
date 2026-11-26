// Stub DB facts: module defaults, ordinal maps, GDK function defaults.

#include "sb/stubdb.h"

#include <cctype>

namespace sb::stubdb {

namespace {
std::string lower(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}
}  // namespace

std::optional<std::string> module_default(const std::string& module) {
  const std::string m = lower(module);
  if (m == "xgameruntime.dll" || m == "d3d12_xs.dll" || m == "d3d12_x.dll" ||
      m == "xg_xs.dll" || m == "acphal.dll" || m == "xapu.dll" || m == "chad.dll" ||
      m == "xcrdapi.dll" || m == "xg_x.dll" || m == "gameinput.dll") {
    return "E_NOTIMPL";
  }
  return std::nullopt;
}

std::optional<std::string> ordinal_name(const std::string& module, std::uint32_t ordinal) {
  const std::string m = lower(module);
  if (m == "gameinput.dll") {
    if (ordinal == 1) {
      return "GameInputCreate";
    }
    return std::nullopt;
  }
  if (m == "xaudio2_9.dll") {
    switch (ordinal) {
      case 1:
        return "XAudio2Create";
      case 2:
        return "CreateAudioReverb";
      case 3:
        return "CreateAudioVolumeMeter";
      case 4:
        return "CreateFX";
      case 5:
        return "X3DAudioCalculate";
      case 6:
        return "X3DAudioInitialize";
      case 7:
        return "CreateAudioReverbV2_8";
      case 8:
        return "XAudio2CreateV2_9";
      case 9:
        return "XAudio2CreateWithVersionInfo";
      case 10:
        return "XAudio2CreateWithSharedContexts";
      default:
        return std::nullopt;
    }
  }
  if (m == "d3d12_x.dll") {
    switch (ordinal) {
      case 7:
        return "D3D12CreateDevice";
      case 9:
        return "D3D12GetDebugInterface";
      case 10:
        return "D3D12SerializeRootSignature";
      case 11:
        return "D3D12XboxSetProcessDebugFlags";
      case 16:
        return "D3DMapEsramMemory";
      case 18:
        return "DXGIXPresentArray";
      case 20:
        return "DXGIXSetVLineNotification";
      default:
        return std::nullopt;
    }
  }
  return std::nullopt;
}

std::optional<std::string> function_default(const std::string& module,
                                             const std::string& function) {
  (void)module;
  const std::string f = lower(function);
  if (f == "xblinitialize" || f == "xblcleanupasync" || f == "hcinitialize" ||
      f == "xnetworkingquerypreferredlocaludpmultiplayerport") {
    return "E_NOTIMPL";
  }
  if (f == "xgameuishowerrordialogasync" || f == "xgameuishowmessagedialogasync" ||
      f == "xgameuishowtextentryasync" || f == "xgameuishowachievementsasync" ||
      f == "xgameuishowplayerprofilecardasync") {
    return "E_ABORT";
  }
  return std::nullopt;
}

}  // namespace sb::stubdb
