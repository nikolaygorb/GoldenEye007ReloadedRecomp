#include "picture.h"

#include <algorithm>
#include <cstring>

#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/presenter.h>

namespace ge::settings::compare
{
  namespace
  {
    constexpr size_t kPixelSize = 4;
    constexpr uint32_t kMaxSide = 8192;
    constexpr uint64_t kMaxPixels = 24u * 1024 * 1024;

    bool Usable(const rex::ui::RawImage &image)
    {
      const size_t row = size_t(image.width) * kPixelSize;
      if (!image.width || !image.height || image.width > kMaxSide || image.height > kMaxSide ||
          uint64_t(image.width) * image.height > kMaxPixels) return false;
      return image.stride >= row && image.data.size() >= row &&
             image.stride <= (image.data.size() - row) / std::max(1u, image.height - 1);
    }

    // The presenter returns padded RGBX rows; the texture takes tight RGBA.
    void PackOpaque(rex::ui::RawImage &image)
    {
      const size_t row = size_t(image.width) * kPixelSize;
      for (uint32_t y = 0; y < image.height; ++y)
      {
        auto *target = image.data.data() + row * y;
        std::memmove(target, image.data.data() + image.stride * y, row);
        for (size_t alpha = kPixelSize - 1; alpha < row; alpha += kPixelSize) target[alpha] = 255;
      }
    }
  }

  Picture CapturePicture(rex::ui::ImmediateDrawer &drawer)
  {
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    auto *presenter = graphics ? graphics->presenter() : nullptr;
    rex::ui::RawImage image;
    if (!presenter || !presenter->CaptureGuestOutput(image) || !Usable(image)) return {};
    PackOpaque(image);
    return drawer.CreateTexture(image.width, image.height, rex::ui::ImmediateTextureFilter::kLinear, false,
                                image.data.data());
  }

  void DrawPicture(const Layout &layout, const Picture &picture, float from, float to)
  {
    if (!picture || from >= to) return;
    auto *draw = ImGui::GetForegroundDrawList();
    draw->PushClipRect({from, layout.picture_min.y}, {to, layout.picture_max.y}, true);
    draw->AddImage(reinterpret_cast<ImTextureID>(picture.get()), layout.picture_min, layout.picture_max);
    draw->PopClipRect();
  }
}
