// utils.h - Utility functions for path handling and config loading
#pragma once

#include <filesystem>

#include <rex/logging/log_category.h>
#include <rex/settings_registry.h>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>

#include <cstdint>
#include <vector>
#else
#include <limits.h>
#include <unistd.h>
#endif

namespace utils
{
  // The folder the executable lives in. The old SDK's
  // rex::filesystem::GetExecutableFolder is gone; this is the same query.
  inline std::filesystem::path ExecutableFolder()
  {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
    {
      return fs::current_path();
    }
    return fs::path(buffer).parent_path();
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size);
    if (_NSGetExecutablePath(buffer.data(), &size) != 0)
    {
      return fs::current_path();
    }
    std::error_code error;
    fs::path exe = fs::weakly_canonical(fs::path(buffer.data()), error);
    return error ? fs::path(buffer.data()).parent_path() : exe.parent_path();
#else
    char buffer[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length <= 0)
    {
      return fs::current_path();
    }
    buffer[length] = '\0';
    return fs::path(buffer).parent_path();
#endif
  }

  // Find the repository root by walking up from the executable location
  inline std::filesystem::path RepoRoot()
  {
    namespace fs = std::filesystem;
    fs::path dir = ExecutableFolder();
    for (int i = 0; i < 6 && !dir.empty() && dir.has_parent_path(); ++i)
    {
      if (fs::exists(dir / "goldeneye007reloadedrecomp_manifest.toml") || fs::exists(dir / "assets"))
      {
        break;
      }
      dir = dir.parent_path();
    }
    return dir;
  }

  // Get the settings directory path
  inline std::filesystem::path SettingsDir() { return RepoRoot() / "settings"; }

  // Load the settings files from the settings directory, at the file layer
  // (the environment and the command line still override them).
  inline void LoadSettingsFiles(rex::SettingsRegistry &settings)
  {
    namespace fs = std::filesystem;
    const fs::path dir = SettingsDir();
    for (const char *file : {"hardware.toml", "mapping.toml"})
    {
      if (const fs::path path = dir / file; fs::exists(path))
      {
        if (auto loaded = settings.Load(path, rex::SettingLayer::kFile); !loaded)
        {
          REXLOG_WARN("could not load {}: {}", path.string(), loaded.error().message);
        }
      }
    }
  }
} // namespace utils
