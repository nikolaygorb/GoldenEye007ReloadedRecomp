#include "settings/config_rollback.h"
#include "settings/input/capture.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
  namespace fs = std::filesystem;

  void Check(bool condition, const char *description)
  {
    if (!condition) throw std::runtime_error(description);
  }

  class TempDirectory
  {
  public:
    TempDirectory()
        : path(fs::temp_directory_path() / ("ge-settings-test-" +
              std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
      Check(fs::create_directory(path), "Could not create temporary directory");
    }

    ~TempDirectory()
    {
      std::error_code error;
      fs::remove_all(path, error);
    }

    const fs::path path;
  };

  void Write(const fs::path &path, std::string_view text)
  {
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    Check(bool(file), "Could not write test file");
  }

  void Rollback()
  {
    using ge::settings::ConfigUndo;
    using ge::settings::RestoreConfigKeys;
    TempDirectory directory;
    const auto path = directory.path / "hardware.toml";
    rex::launcher::Settings files;
    std::string error;
    const std::array changes = {ConfigUndo{{"restore", "2.0"}, "1"},
                                ConfigUndo{{"added", "true"}, {}},
                                ConfigUndo{{"external", "2"}, "1"}};

    Write(path, "# External comment\nrestore = 2 # keep\nadded = true\nexternal = 3\nother = 42\n");
    files.Load(directory.path, {"hardware"}, true);
    Check(!RestoreConfigKeys(files, "hardware", changes, error), "Expected external-edit conflict");
    Check(error.find("external") != std::string::npos, "Conflict must identify its key");
    files.Load(directory.path, {"hardware"}, true);
    Check(files.Get("hardware", "restore") == "1", "Original value was not restored");
    Check(!files.Get("hardware", "added"), "New key was not removed");
    Check(files.Get("hardware", "external") == "3", "External value was overwritten");
    Check(files.Get("hardware", "other") == "42", "Unrelated value was overwritten");
    Check(files.File("hardware")->text.find("# External comment\nrestore = 1 # keep") != std::string::npos,
          "Comments were changed");

    Write(path, "[malformed");
    files.Load(directory.path, {"hardware"}, true);
    Check(!RestoreConfigKeys(files, "hardware", changes, error), "Malformed file was accepted");
    Check(files.File("hardware")->text == "[malformed", "Malformed external file was rewritten");
    fs::remove(path);
    files.Load(directory.path, {"hardware"}, true);
    Check(!RestoreConfigKeys(files, "hardware", changes, error), "Removed file was accepted");
    Check(!fs::exists(path), "Removed file was recreated");
  }

  void Bindings()
  {
    using namespace ge::settings::input;
    Check(ModeFor("bind_third_person") == BindingMode::SingleKey, "Standalone hotkey accepted lists");
    Check(ModeFor("keybind_a") == BindingMode::KeyList, "Gamepad mapping lost list support");
    for (auto key : {"V", "F8", "Shift", ""})
      Check(IsSingleKey(key), "Valid standalone hotkey rejected");
    for (auto key : {"V,F8", "Shift+V", "LMB", "WheelUp", "not-a-key"})
      Check(!IsSingleKey(key), "Invalid standalone hotkey accepted");
    Detach();
    Check(!Start(BindingMode::SingleKey), "Capture started without a window or InputSystem");
    Check(!Take(), "Disconnected listener returned a stale result");
  }
}

int main(int argc, char **argv)
{
  try
  {
    Check(argc == 2, "Expected a test name");
    const std::string_view test(argv[1]);
    if (test == "rollback") Rollback();
    else if (test == "bindings") Bindings();
    else Check(false, "Unknown test");
    return 0;
  }
  catch (const std::exception &error)
  {
    std::cerr << error.what() << '\n';
    return 1;
  }
}