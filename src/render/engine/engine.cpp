#include "engine.h"

#include "device_layout.h"
#include "scene_probe.h"

#include <chrono>
#include <filesystem>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

REXCVAR_DEFINE_STRING(
    ge_engine_report_dir, "", "Render/Engine",
    "Scene diagnostics parent folder (producer report, trace, SDK probe and frame exports); "
    "each run creates a subfolder. Empty: no files.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace ge::engine
{
void ConfigureRenderer()
{
  // The title uploads the object's world matrix to VS c4-c7
  // (sub_824C2508, sub_823E4108). Camera c0-c3 must not identify copies.
  constexpr const char *kIdentity = "native_scene_object_motion_identity";
  if (rex::cvar::GetFlagByName(kIdentity).empty() && rex::cvar::SetFlagByName(kIdentity, "4-7"))
    REXLOG_INFO("GoldenEye engine: {} = 4-7 (object transform)", kIdentity);
}

// The XEX is the one the code was generated from (the SDK's xex_image_check),
// so the hooked functions and GoldenEye's addresses hold.
void Initialize()
{
  auto *runtime = rex::Runtime::instance();
  if (!runtime || !runtime->memory())
    return;
  struct Entry
  {
    uint32_t address, words[3];
  };
  // Retail XEX 415608AF / 40583A82, fingerprint 9FD51F283B9F3840.
  constexpr Entry entries[] = {
      {0x82386550u, {0x806300E0u, 0x48143804u, 0x806300E0u}},
      {0x82386558u, {0x806300E0u, 0x48143844u, 0x7D8802A6u}},
      {0x823C85B8u, {0x7D8802A6u, 0x48349141u, 0xDBC1FFB0u}},
      {0x824D0178u, {0x7D8802A6u, 0x48241585u, 0x9421FF70u}},
      {0x8260C060u, {0x7D8802A6u, 0x48105695u, 0xDBE1FFB0u}},
      {0x82616370u, {0x7D8802A6u, 0x9181FFF8u, 0xFBE1FFF0u}},
      {0x82616530u, {0x7D8802A6u, 0x9181FFF8u, 0xFBE1FFF0u}},
      {0x82671290u, {0x7D8802A6u, 0x480A0475u, 0x9421FF80u}},
      {0x826712D8u, {0x7D8802A6u, 0x480A0419u, 0x9421FF60u}},
      {0x826716F0u, {0x7D8802A6u, 0x4809FFE9u, 0x9421FF30u}},
      {0x82676B20u, {0x7D8802A6u, 0x9181FFF8u, 0xFBC1FFE8u}},
      {0x8267D888u, {0x7D8802A6u, 0x48093E59u, 0x9421FE20u}},
      {0x8267FB78u, {0x7D8802A6u, 0x48091B91u, 0x9421FF60u}},
  };
  for (const auto &entry : entries)
  {
    auto *memory = runtime->memory();
    if (memory->QueryRangeAccess(entry.address, 12) == rex::memory::PageAccess::kNoAccess)
    {
      REXLOG_ERROR("GoldenEye engine: hook {:08X} is not mapped; scene producer disabled", entry.address);
      return;
    }
    const auto *bytes = memory->TranslateVirtual<uint8_t *>(entry.address);
    for (size_t i = 0; i < 3; ++i)
      if (Be32(bytes + i * 4) != entry.words[i])
      {
        REXLOG_ERROR("GoldenEye engine: hook {:08X} signature mismatch; scene producer disabled",
                     entry.address);
        return;
      }
  }
  std::filesystem::path directory;
  if (const auto requested = REXCVAR_GET(ge_engine_report_dir); !requested.empty())
  {
    directory = std::filesystem::path(requested) /
                fmt::format("scene-{}", std::chrono::duration_cast<std::chrono::microseconds>(
                                            std::chrono::system_clock::now().time_since_epoch())
                                            .count());
    std::error_code error;
    if (!std::filesystem::create_directories(directory, error) || error)
    {
      REXLOG_ERROR("GoldenEye engine: cannot create report directory {}", directory.string());
      directory.clear();
    }
  }
  scene::Initialize(*runtime, directory);
}

void Shutdown() { scene::Shutdown(); }
} // namespace ge::engine
