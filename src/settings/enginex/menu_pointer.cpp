#include "menu_pointer.h"

#include "../../mouse/mouse_look.h"
#include "../input/capture.h"
#include "guest_menu.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/kernel/xboxkrnl/video.h>
#include <rex/ui/display_aspect.h>
#include <rex/ui/physical_keyboard.h>
#include <rex/ui/window.h>

REXCVAR_DEFINE_BOOL(ge_mouse_menu_pointer, true, "Mouse",
                    "Use the mouse in the main and pause menus and their submenus. Left-click "
                    "selects, right-click goes back, and the wheel scrolls.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ge::enginex
{
  namespace
  {
    using Clock = std::chrono::steady_clock;
    using rex::ui::MouseEvent;
    using Button = MouseEvent::Button;
    constexpr int kWheelDetent = MouseEvent::kScrollPerDetent;
    constexpr uint32_t kButtonY = 0x10, kSelect = 0x20, kButtonX = 0x40, kBack = 0x80;
    constexpr uint32_t kUp = 1, kDown = 2, kLeft = 4, kRight = 8;

    struct Point { float x, y; };
    struct Sample { Point position; float window_aspect; };

    class PointerListener final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      struct Input
      {
        std::optional<Sample> motion, click;
        bool back = false;
        int scroll = 0;
        int adjust = 0;
      };

      void Attach(rex::ui::Window *window)
      {
        if (window_ == window) return;
        if (window_)
        {
          window_->RemoveInputListener(this);
          window_->RemoveListener(this);
        }
        Clear();
        window_ = window;
        if (window_)
        {
          window_->AddInputListener(this, 32);
          window_->AddListener(this);
        }
      }

      Input Poll(uint32_t menu, bool accept)
      {
        std::lock_guard lock(mutex_);
        const auto now = Clock::now();
        if (menu_ != menu || now >= expires_ || !accept) ResetInput();
        menu_ = menu;
        expires_ = now + mouse::kMenuPointerTimeout;
        Input input = std::exchange(input_, {});
        input.scroll = TakeStep(scroll_);
        input.adjust = TakeStep(adjust_);
        return input;
      }

      void OnMouseMove(MouseEvent &event) override
      {
        if (!Active()) return;
        std::lock_guard lock(mutex_);
        if (Clock::now() >= expires_) return;
        input_.motion = Position(event);
        event.set_handled(true);
      }

      void OnMouseDown(MouseEvent &event) override
      {
        if (!Active() || (event.button() != Button::kLeft && event.button() != Button::kRight)) return;
        std::lock_guard lock(mutex_);
        if (Clock::now() >= expires_) return;
        consumed_[size_t(event.button())] = true;
        if (event.button() == Button::kLeft) input_.click = Position(event);
        else input_.back = true;
        event.set_handled(true);
      }

      void OnMouseUp(MouseEvent &event) override
      {
        std::lock_guard lock(mutex_);
        const auto button = size_t(event.button());
        if (button < consumed_.size() && std::exchange(consumed_[button], false)) event.set_handled(true);
      }

      void OnMouseWheel(MouseEvent &event) override
      {
        if (!Active()) return;
        std::lock_guard lock(mutex_);
        if (Clock::now() >= expires_) return;
        auto accumulate = [](int &pending, int delta) {
          pending += std::clamp(delta, -4 * kWheelDetent, 4 * kWheelDetent);
          pending = std::clamp(pending, -4 * kWheelDetent, 4 * kWheelDetent);
        };
        bool keys[256]{};
        const bool shift = rex::ui::QueryFocusedPhysicalKeyboard(*window_, keys) &&
                           keys[size_t(rex::ui::VirtualKey::kShift)];
        if (shift) accumulate(adjust_, event.scroll_y());
        else accumulate(scroll_, event.scroll_y());
        accumulate(adjust_, event.scroll_x());
        event.set_handled(true);
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override { Clear(); }
      void OnDestroying(rex::ui::UIEvent &) override { window_ = nullptr; Clear(); }

    private:
      bool Active() const
      {
        return window_ && REXCVAR_QUERY(bool, ge_mouse_menu_pointer) &&
               mouse::MouseLook::Get().CanUseMenuPointer();
      }

      std::optional<Sample> Position(const MouseEvent &event) const
      {
        const float width = float(window_->GetActualPhysicalWidth());
        const float height = float(window_->GetActualPhysicalHeight());
        if (width <= 0 || height <= 0) return std::nullopt;
        return Sample{{float(event.x()) / width, float(event.y()) / height}, width / height};
      }

      static int TakeStep(int &pending)
      {
        const int step = std::clamp(pending / kWheelDetent, -1, 1);
        pending -= step * kWheelDetent;
        return step;
      }

      void ResetInput()
      {
        input_ = {};
        scroll_ = adjust_ = 0;
      }

      void Clear()
      {
        std::lock_guard lock(mutex_);
        ResetInput();
        consumed_.fill(false);
        menu_ = 0;
        expires_ = {};
      }

      rex::ui::Window *window_ = nullptr;
      std::mutex mutex_;
      uint32_t menu_ = 0;
      Clock::time_point expires_{};
      Input input_;
      int scroll_ = 0, adjust_ = 0;
      std::array<bool, size_t(Button::kX2) + 1> consumed_{};
    } listener;

    // EngineX stores each displayed row's animation node and its highlight quad.
    constexpr uint32_t kDisplayRowCount = 340, kDisplayRows = 344, kDisplayRowSize = 68;
    constexpr uint32_t kFooterCount = 372, kFooters = 376, kFooterSize = 32;
    constexpr uint32_t kRowAnimation = 4, kRowLabel = 20, kNodeFlags = 32, kNodeVisible = 0x40000080;
    constexpr uint32_t kFirstChild = 56, kLinkedNode = 60, kLinkOwner = 68, kWorldBounds = 304;
    constexpr uint32_t kTextNode = 0x8203E918, kQuadNode = 0x82005CF8;
    constexpr uint32_t kRenderer = 0x828750F0;
    constexpr uint32_t kViewProjection = 128;
    using Matrix = std::array<float, 16>;
    std::mutex projection_mutex;
    std::optional<Matrix> menu_projection;

    float ReadFloat(const uint8_t *bytes) { return std::bit_cast<float>(ReadWord(bytes)); }

    bool Visible(const uint8_t *node) { return (ReadWord(node + kNodeFlags) & kNodeVisible) == kNodeVisible; }

    uint32_t LinkedQuad(uint8_t *base, uint32_t owner)
    {
      const auto address = ReadWord(rex::memory::GuestPtr(base, owner) + kLinkedNode);
      if (!address) return 0;
      const auto *node = rex::memory::GuestPtr(base, address);
      return ReadWord(node) == kQuadNode && ReadWord(node + kLinkOwner) == owner ? address : 0;
    }

    uint32_t ButtonHint(uint8_t *base, const uint8_t *label)
    {
      if (ReadWord(label) != kTextNode || !Visible(label)) return 0;
      const auto address = ReadWord(label + kTextString);
      if (!address) return 0;
      const auto *bytes = rex::memory::GuestPtr(base, address);
      const size_t size = (size_t(bytes[-4]) << 8) | bytes[-3];
      std::array<char16_t, 64> text{};
      const size_t length = std::min(size, text.size());
      for (size_t i = 0; i < length; ++i)
        text[i] = char16_t((uint16_t(bytes[i * 2]) << 8) | bytes[i * 2 + 1]);
      const std::u16string_view caption(text.data(), length);
      if (caption.starts_with(u"##BUT_MENUSELECT") || caption.contains(u'\uFD04')) return kSelect;
      if (caption.starts_with(u"##BUT_MENUCANCEL") || caption.contains(u'\uFD05')) return kBack;
      if (caption.contains(u'\uFD06')) return kButtonX;
      if (caption.contains(u'\uFD07')) return kButtonY;
      return 0;
    }

    float SafeArea(std::string_view flag)
    {
      const auto setting = rex::cvar::GetFlagByName(flag);
      int percent = 100;
      std::from_chars(setting.data(), setting.data() + setting.size(), percent);
      return percent > 0 && percent < 100 ? float(percent) / 100.0f : 1.0f;
    }

    Point GuestPoint(const Sample &sample, float video_aspect)
    {
      // Match the presenter's centered output rectangle, including overscan cropping.
      const bool overscan = rex::cvar::GetFlagByName("present_allow_overscan_cutoff") == "true";
      const bool letterbox = rex::cvar::GetFlagByName("present_letterbox") == "true";
      const bool wide = sample.window_aspect > video_aspect;
      const float safe = overscan ? SafeArea(wide ? "present_safe_area_y" : "present_safe_area_x") : 1.0f;
      const float fit = wide ? video_aspect / sample.window_aspect : sample.window_aspect / video_aspect;
      const float long_axis = letterbox ? std::min(1.0f, fit / safe) : 1.0f;
      const float short_axis = 1.0f / std::max(fit, safe);
      return {0.5f + (sample.position.x - 0.5f) / (wide ? long_axis : short_axis),
              0.5f + (sample.position.y - 0.5f) / (wide ? short_axis : long_axis)};
    }

    std::optional<Point> Project(const Matrix &matrix, float x, float y, float z)
    {
      const float w = x * matrix[3] + y * matrix[7] + z * matrix[11] + matrix[15];
      if (!(w > 0)) return std::nullopt;
      const float clip_x = x * matrix[0] + y * matrix[4] + z * matrix[8] + matrix[12];
      const float clip_y = x * matrix[1] + y * matrix[5] + z * matrix[9] + matrix[13];
      return Point{0.5f + 0.5f * clip_x / w, 0.5f - 0.5f * clip_y / w};
    }

    struct Rect
    {
      float left, top, right, bottom;

      bool Contains(Point point) const
      {
        return point.x >= left && point.x <= right && point.y >= top && point.y <= bottom;
      }
    };

    std::optional<Rect> ProjectBounds(const Matrix &matrix, const uint8_t *node, bool footer = false)
    {
      const auto *bounds = node + kWorldBounds;
      const float min_y = ReadFloat(bounds + 4), max_y = ReadFloat(bounds + 20);
      // Footer text renders above its authored text box, with the box top as its baseline.
      const float offset = footer ? max_y - min_y : 0.0f;
      const auto low = Project(matrix, ReadFloat(bounds), min_y + offset, ReadFloat(bounds + 8));
      const auto high = Project(matrix, ReadFloat(bounds + 16), max_y + offset, ReadFloat(bounds + 24));
      if (!low || !high || !(low->x < high->x && high->y < low->y)) return std::nullopt;
      return Rect{low->x, high->y, high->x, low->y};
    }

    struct MenuHit
    {
      std::optional<uint32_t> focus;
      uint32_t adjust = 0;
      uint32_t press = kSelect;
    };

    std::optional<MenuHit> HitMenu(uint8_t *base, const uint8_t *menu, const Sample &sample)
    {
      // The presenter shows the frame at the shape the game draws for (ultrawide), else the video mode's.
      float video_aspect = float(rex::ui::display_aspect::GetTitleFrameAspect().value());
      if (!(video_aspect > 0))
      {
        rex::system::X_VIDEO_MODE mode{};
        rex::kernel::xboxkrnl::VdQueryVideoMode(&mode);
        video_aspect = float(mode.display_width) / float(mode.display_height);
      }
      const auto point = GuestPoint(sample, video_aspect);
      if (point.x < 0 || point.x > 1 || point.y < 0 || point.y > 1) return std::nullopt;

      const auto rows = ReadWord(menu + kDisplayRows);
      const auto display_count = ReadWord(menu + kDisplayRowCount);
      const bool indexed = menu[kIndexed] != 0;
      const bool dialog = ReadWord(menu + kMenuUid) == kInfoDialogUid;
      const auto visible = indexed ? std::min(ReadWord(menu + kVisibleCount), display_count) : display_count;
      const auto count = ReadWord(menu + kRowCount);
      const auto scroll = ReadWord(menu + kScroll);

      Matrix matrix;
      {
        std::lock_guard lock(projection_mutex);
        if (!menu_projection) return std::nullopt;
        matrix = *menu_projection;
      }

      std::optional<MenuHit> hit;
      float distance = 1.0f;
      for (uint32_t index = 0; rows && visible <= kMaxRows && index < visible; ++index)
      {
        const auto *row = rex::memory::GuestPtr(base, rows + index * kDisplayRowSize);
        // sub_82179268 maps fixed layouts by row ID and scrolling lists by position.
        const auto id = ReadWord(row);
        const auto focus = indexed ? scroll + index : id;
        if (focus >= kMaxRows || (indexed && (count > kMaxRows || id != index + 1 || focus >= count))) continue;
        const auto *slot = menu + kRows + focus * kSlotSize;
        const auto entry = ReadWord(slot);
        if (!dialog && (!entry || (ReadWord(slot + 8) & 3))) continue;
        const auto animation = ReadWord(row + kRowAnimation);
        if (!animation) continue;
        const auto *animation_node = rex::memory::GuestPtr(base, animation);
        if (!Visible(animation_node)) continue;
        const auto child = ReadWord(animation_node + kFirstChild);
        if (!child) continue;
        const auto *panel = rex::memory::GuestPtr(base, child);
        // Native value rows link the text to a backdrop split into label and value panels.
        const auto backdrop = ReadWord(panel) == kTextNode ? LinkedQuad(base, child) : 0;
        if (backdrop) panel = rex::memory::GuestPtr(base, backdrop);
        const auto bounds = ProjectBounds(matrix, panel);
        if (!bounds) continue;
        if (dialog)
        {
          const auto label = ReadWord(row + kRowLabel);
          if (bounds->Contains(point) && label)
          {
            if (const auto press = ButtonHint(base, rex::memory::GuestPtr(base, label)))
              return MenuHit{std::nullopt, 0, press};
          }
          continue;
        }
        uint32_t adjust = 0;
        const auto type = ReadWord(rex::memory::GuestPtr(base, entry) + 4) >> 16;
        if (backdrop && type >= 3 && type <= 5)
        {
          if (const auto link = LinkedQuad(base, backdrop))
          {
            const auto *value = rex::memory::GuestPtr(base, link);
            const auto value_bounds = ProjectBounds(matrix, value);
            if (value_bounds && value_bounds->Contains(point))
              adjust = point.x < (value_bounds->left + value_bounds->right) * 0.5f ? kLeft : kRight;
          }
        }
        if (!adjust && !bounds->Contains(point)) continue;
        const float from_center = std::abs(point.y - (bounds->top + bounds->bottom) * 0.5f);
        if (from_center < distance)
        {
          distance = from_center;
          hit = MenuHit{focus, adjust};
        }
      }
      if (hit) return hit;

      const auto footers = ReadWord(menu + kFooters);
      const auto footer_count = ReadWord(menu + kFooterCount);
      for (uint32_t i = 0; footers && footer_count <= kMaxRows && i < footer_count; ++i)
      {
        const auto *footer = rex::memory::GuestPtr(base, footers + i * kFooterSize);
        const auto animation = ReadWord(footer);
        if (!animation) continue;
        const auto child = ReadWord(rex::memory::GuestPtr(base, animation) + kFirstChild);
        if (!child) continue;
        const auto *label = rex::memory::GuestPtr(base, child);
        const auto press = ButtonHint(base, label);
        if (!press) continue;
        const auto bounds = ProjectBounds(matrix, label, true);
        if (bounds && bounds->Contains(point)) return MenuHit{std::nullopt, 0, press};
      }
      return std::nullopt;
    }
  }

  void AttachMenuPointer(rex::ui::Window *window)
  {
    listener.Attach(window);
    std::lock_guard lock(projection_mutex);
    menu_projection.reset();
  }

  void CaptureMenuProjection(uint8_t *base, uint32_t renderer)
  {
    if (renderer != kRenderer || !REXCVAR_QUERY(bool, ge_mouse_menu_pointer)) return;
    const auto *data = rex::memory::GuestPtr(base, renderer);
    // EngineX draws front-end and pause menus from the same camera at (0, 0, -19).
    // The scene and interface use the renderer's matrix in turn during campaign pause.
    constexpr Matrix view = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 19, 1};
    for (size_t i = 0; i < view.size(); ++i)
      if (!(std::abs(ReadFloat(data + i * 4) - view[i]) < 0.0001f)) return;

    Matrix projection;
    for (size_t i = 0; i < projection.size(); ++i)
      projection[i] = ReadFloat(data + kViewProjection + i * 4);
    std::lock_guard lock(projection_mutex);
    menu_projection = projection;
  }

  void UpdateMenuPointer(uint8_t *base, uint32_t address, uint32_t &pressed, uint32_t &buttons)
  {
    if (!REXCVAR_QUERY(bool, ge_mouse_menu_pointer) || !REXCVAR_QUERY(bool, mnk_mode)) return;
    auto *menu = rex::memory::GuestPtr(base, address);
    // Input owner, transition flag, and open state in sub_8217B380.
    if (!menu[100] || menu[101] || ReadWord(menu + 1008) != 2 ||
        (!ReadWord(menu + kDisplayRows) && !ReadWord(menu + kFooters))) return;

    mouse::MouseLook::Get().KeepMenuPointer();
    const bool native_input = (pressed & (kButtonY | kSelect | kButtonX | kBack)) ||
                              (buttons & (kUp | kDown | kLeft | kRight));
    const auto input = listener.Poll(address, !native_input && !settings::input::Busy());
    if (input.back)
    {
      pressed |= kBack;
      return;
    }
    const auto &point = input.click ? input.click : input.motion;
    if (point)
    {
      if (const auto hit = HitMenu(base, menu, *point))
      {
        if (hit->focus) WriteWord(menu + kFocus, *hit->focus);
        if (input.click)
        {
          if (hit->adjust) buttons |= hit->adjust;
          else pressed |= hit->press;
        }
      }
    }
    if (input.click) return;
    if (input.scroll) buttons |= input.scroll > 0 ? kUp : kDown;
    else if (input.adjust) buttons |= input.adjust > 0 ? kRight : kLeft;
  }
}
