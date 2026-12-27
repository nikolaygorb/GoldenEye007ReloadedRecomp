#include "text.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <filesystem>

#include <rex/filesystem.h>
#include <rex/logging.h>

namespace ge::settings::compare
{
  namespace
  {
    // The atlas is built once, before the window's size is known: one font for
    // each range of sizes keeps the text sharp.
    constexpr std::array kFontSizes{24.f, 48.f, 96.f};
    std::array<ImFont *, kFontSizes.size()> fonts{};

    ImFont *FontFor(float size)
    {
      for (size_t i = 0; i < fonts.size(); ++i)
        if (fonts[i] && (size <= kFontSizes[i] || i + 1 == fonts.size())) return fonts[i];
      return ImGui::GetFont();
    }
  }

  void AddFonts(ImFontAtlas *atlas)
  {
    const auto file = rex::filesystem::GetExecutableFolder() / "launcher" / "fonts" / "Cinzel-Bold.ttf";
    const auto path = rex::path_to_utf8(file);
    std::error_code error;
    // ImGui asserts on a missing file.
    if (!std::filesystem::is_regular_file(file, error))
    {
      REXLOG_WARN("Compare graphics: no {}, the overlay's font is used", path);
      return;
    }
    for (size_t i = 0; i < fonts.size(); ++i)
      fonts[i] = atlas->AddFontFromFileTTF(path.c_str(), kFontSizes[i]);
  }

  void DrawLabel(const Layout &layout, float center, float y, float room, ImU32 color, const std::string &text)
  {
    const float full = 23 * layout.scale;
    const float width = std::max(1.f, FontFor(full)->CalcTextSizeA(full, FLT_MAX, 0, text.c_str()).x);
    const float fit = std::min(1.f, room * layout.Width() / width);
    const float size = full * fit;
    const ImVec2 position{layout.X(center) - width * fit / 2, y - size / 2};
    ImGui::GetForegroundDrawList()->AddText(FontFor(size), size, position, color, text.c_str());
  }
}
