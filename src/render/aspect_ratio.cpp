#include "aspect_ratio.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <rex/ui/display_aspect.h>

#include "engine/device_layout.h"

REX_EXTERN(__imp__sub_8260D188); // Device video setup: screen size and aspect from the video mode.
REX_EXTERN(__imp__sub_823C7B60); // Window viewport placement (keeps 16:9 when +7614 is set).
REX_EXTERN(__imp__sub_823D0430); // View projection (view, projection description, matrix, f1 width / height).
REX_EXTERN(__imp__sub_823C6768); // A window's view projection with width / height 1 (2D: HUD, menus).
REX_EXTERN(__imp__sub_823C9D58); // A window's view projection from its camera, each frame.
REX_EXTERN(__imp__sub_8266CB58); // D3D SetVertexShaderConstantF(device, first, data, vec4 count).
REX_EXTERN(__imp__sub_823D2598); // A movie's frame (RGB) set in a material (material, shader, movie).
REX_EXTERN(__imp__sub_823D2680); // The same for YCrCb (Bink) frames.
REX_EXTERN(__imp__sub_823E30B8); // Text in a window's 1000 x 1000 units (window text, rectangle, string, style).
REX_EXTERN(__imp__sub_824110F0); // Vertices of rotated quads in a window's 1000 x 1000 units.

namespace
{
  namespace display = rex::ui::display_aspect;
  using ge::engine::Be16;
  using ge::engine::Be32;

  // The device (0x828750F0) + 216: the screen's aspect, 16/9 or 4/3 (sub_8260D188).
  constexpr uint32_t kScreenAspect = 0x828751C8;
  // The device: view, projection (D3D row vectors).
  constexpr uint32_t kDevice = 0x828750F0, kDeviceProjection = 64;

  // Window viewport: rectangle asked for and placed, x / y / width / height in 0..1000.
  constexpr uint32_t kBaseRect = 1288, kPlacedRect = 1304;
  // Window viewport: the render target it is drawn to: 2 and 3 are the screen's (sub_823CC650), 0 none;
  // the others are textures (the radar's map and the phone: 29 and 30).
  constexpr uint32_t kTarget = 6700;
  // Window viewport: its text in 1000 x 1000 units.
  constexpr uint32_t kWindowText = 7424;
  // Window viewport: byte set when the window keeps the game's 16:9 design.
  constexpr uint32_t kKeepDesignAspect = 7614;

  // Projection description: byte set for a perspective projection, clear for an orthographic one.
  // sub_823D0430 first copies the description to the view + 8.
  constexpr uint32_t kPerspective = 44;
  // sub_823C9D58 (a window's camera) returning from building its projection.
  constexpr uint32_t kWindowProjection = 0x823C9DC4;

  // sub_824C2508 (a mesh section's draw) returning from uploading its world matrix.
  constexpr uint32_t kMeshWorldUpload = 0x824C2624;
  // Mesh instance: world matrix, section index (signed 16 bits), geometry (+28 -> +44: sections).
  constexpr uint32_t kInstanceWorld = 96, kInstanceSection = 90, kInstanceGeometry = 236;
  // Mesh section: the bounds of its vertices (min, max), its list of materials (+24 -> +28: the
  // material, +28: the next).
  constexpr uint32_t kSectionBytes = 64, kSectionMin = 0, kSectionMax = 16, kSectionMaterials = 52;
  // Material +40 -> +28: its shader; there the texture names' count and table (16-byte entries).
  constexpr uint32_t kShaderTextures = 60, kShaderTextureTable = 88;

  // Text: scales of a thousandth of the window, and the style's byte for text that keeps its shape
  // (height * aspect / 16:9).
  constexpr uint32_t kTextScaleX = 140, kTextScaleY = 144, kTextKeepShape = 56;
  // sub_8240C9E0 (debug statistics) draws text that is not a window's.
  constexpr uint32_t kDebugTextBegin = 0x8240C9E0, kDebugTextEnd = 0x8240D374;

  constexpr display::Ratio kDesign{16, 9};
  constexpr display::Ratio kMax{32, 9};

  std::mutex g_mutex;
  std::atomic<bool> g_resolved{false};
  uint32_t g_generation = 0;
  // The ultrawide aspect the game draws for, 0 while it keeps its own.
  std::atomic<float> g_aspect{0.f};
  // The class (virtual table) of the materials movies are shown with, 0 until the first movie.
  std::atomic<uint32_t> g_material_class{0};
  // The window whose projection is being built: by sub_823C6768 (a tail call), by sub_823C9D58.
  thread_local uint32_t t_2d_window = 0, t_camera_window = 0;

  float BeFloat(const uint8_t *p) { return std::bit_cast<float>(Be32(p)); }
  void PutBeFloat(uint8_t *p, float value) { ge::engine::PutBe32(p, std::bit_cast<uint32_t>(value)); }

  float DesignAspect() { return float(kDesign.value()); }

  // A rectangle in 0..1000 from the left edge to the right one.
  bool FullWidth(const uint8_t *rect) { return std::abs(BeFloat(rect)) < 0.5f && BeFloat(rect + 8) > 999.5f; }

  bool DrawnToTexture(const uint8_t *viewport)
  {
    const uint32_t target = Be32(viewport + kTarget);
    return target != 0 && target != 2 && target != 3;
  }

  // The window is drawn to the screen, as wide as it.
  bool WideWindow(const uint8_t *viewport)
  {
    return !DrawnToTexture(viewport) && FullWidth(viewport + kPlacedRect);
  }

  void WriteScreenAspect(uint8_t *base)
  {
    const float aspect = g_aspect.load(std::memory_order_acquire);
    if (aspect > 0.f)
      ge::engine::PutBe32(base + kScreenAspect, std::bit_cast<uint32_t>(aspect));
  }

  // A pointer stored relative to itself, 0 for none.
  uint32_t Relative(const uint8_t *base, uint32_t address)
  {
    const uint32_t offset = Be32(base + address);
    return offset ? address + offset : 0;
  }

  // The section is drawn with a material whose shader has a movie's textures (MovieYTexture,
  // MovieTextureRGB, ...).
  bool IsMovie(const uint8_t *base, uint32_t section)
  {
    const uint32_t material_class = g_material_class.load(std::memory_order_relaxed);
    if (!material_class)
      return false;
    uint32_t entry = Be32(base + section + kSectionMaterials);
    for (int i = 0; entry && i < 16; ++i, entry = Be32(base + entry + 28))
    {
      const uint32_t resource = Be32(base + entry + 24);
      const uint32_t material = resource ? Be32(base + resource + 28) : 0;
      if (!material || Be32(base + material) != material_class)
        continue;
      const uint32_t shader_resource = Be32(base + material + 40);
      const uint32_t shader = shader_resource ? Be32(base + shader_resource + 28) : 0;
      if (!shader)
        continue;
      const uint32_t count = std::min(Be32(base + shader + kShaderTextures), 32u);
      const uint32_t table = count ? Relative(base, shader + kShaderTextureTable) : 0;
      for (uint32_t t = 0; table && t < count; ++t)
      {
        const uint32_t name = Relative(base, table + t * 16);
        if (name && std::memcmp(base + name, "Movie", 5) == 0)
          return true;
      }
    }
    return false;
  }

  // Where a mesh lands in a window's 2D, in clip space (-1..1 is the whole window).
  struct Extent
  {
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    bool straight = false; // Its sides are parallel to the screen's.
  };

  // View and projection of 2D: clip x = world * x[0..2] + x[3], and the same for y.
  struct Flat
  {
    float x[4], y[4];
    float shape = 0; // Width / height of what it shows, 0 when the projection is a perspective one.
  };

  Flat DeviceFlat(const uint8_t *base)
  {
    const uint8_t *view = base + kDevice, *projection = view + kDeviceProjection;
    Flat flat{};
    // An orthographic projection has m[2][3] = 0 and m[3][3] = 1; width / height = m11 / m00.
    if (std::abs(BeFloat(projection + 44)) > 1e-4f || std::abs(BeFloat(projection + 60) - 1.f) > 1e-4f)
      return flat;
    const float px = BeFloat(projection), py = BeFloat(projection + 20);
    if (px == 0.f || py == 0.f)
      return flat;
    flat.shape = std::abs(py / px);
    for (int row = 0; row < 4; ++row)
    {
      for (int k = 0; k < 3; ++k)
      {
        const float v = BeFloat(view + row * 16 + k * 4);
        flat.x[row] += v * BeFloat(projection + k * 16);
        flat.y[row] += v * BeFloat(projection + k * 16 + 4);
      }
    }
    flat.x[3] += BeFloat(projection + 48);
    flat.y[3] += BeFloat(projection + 52);
    return flat;
  }

  Extent MeshExtent(const uint8_t *base, const uint8_t *world, uint32_t section, const Flat &flat)
  {
    // Along each of the mesh's axes: half its size in clip space; and its centre.
    float half_x[3], half_y[3];
    float cx = flat.x[3], cy = flat.y[3];
    for (int k = 0; k < 3; ++k)
    {
      cx += BeFloat(world + 48 + k * 4) * flat.x[k];
      cy += BeFloat(world + 48 + k * 4) * flat.y[k];
    }
    for (int axis = 0; axis < 3; ++axis)
    {
      const float low = BeFloat(base + section + kSectionMin + axis * 4);
      const float high = BeFloat(base + section + kSectionMax + axis * 4);
      float x = 0, y = 0;
      for (int k = 0; k < 3; ++k)
      {
        const float m = BeFloat(world + axis * 16 + k * 4);
        x += m * flat.x[k];
        y += m * flat.y[k];
      }
      cx += x * (low + high) * 0.5f;
      cy += y * (low + high) * 0.5f;
      half_x[axis] = std::abs(x * (high - low) * 0.5f);
      half_y[axis] = std::abs(y * (high - low) * 0.5f);
    }
    const float w = half_x[0] + half_x[1] + half_x[2], h = half_y[0] + half_y[1] + half_y[2];
    Extent extent{cx - w, cx + w, cy - h, cy + h};
    extent.straight = w - std::max({half_x[0], half_x[1], half_x[2]}) <= w * 0.02f &&
                      h - std::max({half_y[0], half_y[1], half_y[2]}) <= h * 0.02f;
    return extent;
  }

  // A layer made to reach the edges of the 16:9 screen, whose half is `design` wide in clip space:
  // it spans it, or is a tall piece of one at a side edge. What waits outside the 16:9 screen
  // is moved outside the wide one the same way.
  bool ReachesDesignEdges(const Extent &e, float design)
  {
    const float edge = design * 0.98f;
    if (!std::isfinite(e.x0) || !std::isfinite(e.x1) || !std::isfinite(e.y0) || !std::isfinite(e.y1) ||
        !e.straight || e.x1 <= e.x0)
      return false;
    if (e.x0 <= -0.98f && e.x1 >= 0.98f)
      return false; // Already as wide as the screen.
    if (e.x0 >= edge || e.x1 <= -edge)
      return true;
    const bool left = e.x0 <= -edge, right = e.x1 >= edge;
    const float height = std::min(e.y1, 1.f) - std::max(e.y0, -1.f);
    return (left && right) || ((left || right) && height >= 0.8f);
  }

  void RememberMaterialClass(const uint8_t *base, uint32_t material)
  {
    if (material)
      g_material_class.store(Be32(base + material), std::memory_order_relaxed);
  }
} // namespace

namespace ge::aspect
{
  void Update(uint8_t *base)
  {
    if (g_resolved.load(std::memory_order_acquire))
      return;
    std::lock_guard lock(g_mutex);
    if (g_resolved.load(std::memory_order_relaxed))
      return;
    const uint32_t generation = display::GetGeneration();
    if (generation == g_generation)
      return;
    g_generation = generation;
    const auto request = display::GetRequest();
    // auto: the window's shape isn't known until the presenter has connected to it.
    if (request.mode == display::Mode::kAuto && !request.ratio.valid())
      return;
    const auto ratio = display::Clamp(request.ratio, kDesign, kMax);
    // A 16:9 screen, or one within 1% of it (1366x768), keeps the game's picture.
    if (ratio.valid() && ratio.value() > kDesign.value() * 1.01)
    {
      g_aspect.store(float(ratio.value()), std::memory_order_release);
      WriteScreenAspect(base);
      display::SetTitleFrameAspect(ratio);
      REXLOG_INFO("aspect: the game draws for {}:{} ({:.4f}), 2D keeps its 16:9 layout in the centre",
                  ratio.x, ratio.y, ratio.value());
    }
    else if (request.mode != display::Mode::kOriginal)
    {
      REXLOG_INFO("aspect: display_aspect asks for {}:{}, the game keeps its 16:9 picture",
                  request.ratio.x, request.ratio.y);
    }
    g_resolved.store(true, std::memory_order_release);
  }
} // namespace ge::aspect

// The device sets the screen's aspect from the video mode: put the ultrawide one back.
REX_HOOK_RAW(sub_8260D188)
{
  __imp__sub_8260D188(ctx, base);
  ge::aspect::Update(base);
  WriteScreenAspect(base);
}

// A window is placed when it is made, and again when its rectangle or its target changes. One as
// wide as the screen is drawn at the full width instead of in the centred 16:9 part, one drawn to
// a texture fills it as it does on a 16:9 screen.
REX_HOOK_RAW(sub_823C7B60)
{
  ge::aspect::Update(base);
  uint8_t *v = base + ctx.r3.u32;
  const uint8_t keep = v[kKeepDesignAspect];
  if (g_aspect.load(std::memory_order_acquire) > 0.f &&
      (DrawnToTexture(v) || FullWidth(v + kBaseRect)))
    v[kKeepDesignAspect] = 0;
  __imp__sub_823C7B60(ctx, base);
  v[kKeepDesignAspect] = keep;
}

REX_HOOK_RAW(sub_823C6768)
{
  t_2d_window = ctx.r3.u32;
  __imp__sub_823C6768(ctx, base);
  t_2d_window = 0;
}

REX_HOOK_RAW(sub_823C9D58)
{
  const uint32_t outer = std::exchange(t_camera_window, ctx.r3.u32);
  __imp__sub_823C9D58(ctx, base);
  t_camera_window = outer;
}

// A view's projection. The perspective one is aspect * f1 (the window's width / height) wide; the
// orthographic one is view[28] * f1 wide and view[32] high, without the aspect.
// From sub_823C6768 (2D: the HUD, menus, movies) f1 is 1 and view[28] / view[32] 16/9: in a
// window as wide as the screen it is made as wide as the screen. From sub_823C9D58 f1 is
// the window's in 0..1000 units on both axes: the aspect / 16:9 is put in, as the perspective
// projection has it. In a window drawn to a texture both are what they are on a 16:9 screen.
REX_HOOK_RAW(sub_823D0430)
{
  const float aspect = g_aspect.load(std::memory_order_acquire);
  const uint32_t window_2d = std::exchange(t_2d_window, 0);
  const uint32_t camera_window = uint32_t(ctx.lr) == kWindowProjection ? t_camera_window : 0;
  const uint32_t window = window_2d ? window_2d : camera_window;
  if (aspect <= 0.f || !window)
  {
    __imp__sub_823D0430(ctx, base);
    return;
  }
  const uint8_t *v = base + window;
  const bool perspective = base[ctx.r4.u32 + kPerspective] != 0;
  const bool texture = DrawnToTexture(v);
  const double widen = double(aspect) / kDesign.value(), width_height = ctx.f1.f64;
  if (perspective)
  {
    if (texture)
      ctx.f1.f64 = double(float(width_height / widen));
  }
  else if (!texture && (!window_2d || FullWidth(v + kPlacedRect)))
  {
    ctx.f1.f64 = double(float(width_height * widen));
  }
  __imp__sub_823D0430(ctx, base);
}

// The world matrix (c4..c7) of a mesh's draw. Under a window's 2D projection as wide as the screen,
// a layer that covers the 16:9 screen is stretched to the screen's width around its centre, in
// the constants of this draw only; the HUD's parts and movies are left as they are.
REX_HOOK_RAW(sub_8266CB58)
{
  const float aspect = g_aspect.load(std::memory_order_acquire);
  const uint32_t d3d = ctx.r3.u32, data = ctx.r5.u32;
  const bool mesh =
      aspect > 0.f && uint32_t(ctx.lr) == kMeshWorldUpload && ctx.r4.u32 == 4 && ctx.r6.u32 == 4;
  __imp__sub_8266CB58(ctx, base);
  if (!mesh)
    return;
  const Flat flat = DeviceFlat(base);
  if (std::abs(flat.shape - aspect) > aspect * 0.01f)
    return;
  const uint32_t instance = data - kInstanceWorld;
  const uint32_t geometry = Be32(base + instance + kInstanceGeometry);
  const uint32_t mesh_data = geometry ? Be32(base + geometry + 28) : 0;
  const uint32_t sections = mesh_data ? Be32(base + mesh_data + 44) : 0;
  if (!sections)
    return;
  const uint32_t section =
      sections + uint32_t(int32_t(int16_t(Be16(base + instance + kInstanceSection)))) * kSectionBytes;
  const uint8_t *world = base + data;
  const float design = DesignAspect() / aspect;
  // Clip x has to depend on world x only.
  const bool plain = std::abs(flat.x[1]) + std::abs(flat.x[2]) <= std::abs(flat.x[0]) * 1e-3f;
  if (!plain || !ReachesDesignEdges(MeshExtent(base, world, section, flat), design) || IsMovie(base, section))
    return;

  // Row vectors: x' = x * m00 + y * m10 + z * m20 + m30.
  const float widen = 1.f / design;
  uint8_t *constants = base + d3d + ge::engine::kConstantBegin + 4 * 16;
  for (uint32_t row = 0; row < 3; ++row)
    PutBeFloat(constants + row * 16, BeFloat(world + row * 16) * widen);
  PutBeFloat(constants + 48, BeFloat(world + 48) * widen + flat.x[3] / flat.x[0] * (widen - 1.f));
}

// Movies' materials: their class tells IsMovie which materials it can look into.
REX_HOOK_RAW(sub_823D2598)
{
  RememberMaterialClass(base, ctx.r3.u32);
  __imp__sub_823D2598(ctx, base);
}

REX_HOOK_RAW(sub_823D2680)
{
  RememberMaterialClass(base, ctx.r3.u32);
  __imp__sub_823D2680(ctx, base);
}

// Text placed in a window's 1000 x 1000 units: its width follows the window's, and its height is
// multiplied by aspect / 16:9. Both are brought back to the size they have on a 16:9 screen; the
// rectangle it is aligned in is not changed.
REX_HOOK_RAW(sub_823E30B8)
{
  const float aspect = g_aspect.load(std::memory_order_acquire);
  const uint32_t text = ctx.r3.u32, caller = uint32_t(ctx.lr);
  const uint32_t style = ctx.r6.u32 ? ctx.r6.u32 : text;
  if (aspect <= 0.f || !text || !base[style + kTextKeepShape] ||
      (caller >= kDebugTextBegin && caller < kDebugTextEnd))
  {
    __imp__sub_823E30B8(ctx, base);
    return;
  }
  uint8_t *t = base + text;
  const float design = DesignAspect() / aspect;
  const float x = BeFloat(t + kTextScaleX), y = BeFloat(t + kTextScaleY);
  if (WideWindow(t - kWindowText))
    PutBeFloat(t + kTextScaleX, x * design);
  PutBeFloat(t + kTextScaleY, y * design);
  __imp__sub_823E30B8(ctx, base);
  PutBeFloat(t + kTextScaleX, x);
  PutBeFloat(t + kTextScaleY, y);
}

// Rotated quads in a window's 1000 x 1000 units (objective and target icons): made square with
// 16:9, so in a window as wide as the screen they are narrowed around the group's centre, which stays
// where it is (over the thing they mark). Fills that reach the window's sides are left alone.
// r4: vertex cursor (declaration, address), r8: quads (x, y, width, height, ...; 64 bytes), r9: count.
REX_HOOK_RAW(sub_824110F0)
{
  const float aspect = g_aspect.load(std::memory_order_acquire);
  const uint32_t cursor = ctx.r4.u32, quads = ctx.r8.u32, count = ctx.r9.u32;
  const uint32_t thread = Be32(base + ctx.r13.u32);
  const uint32_t render = thread ? Be32(base + thread + 8) : 0;
  const uint32_t viewport = render ? Be32(base + render + 564) : 0;
  bool narrow = aspect > 0.f && count && viewport && WideWindow(base + viewport);
  float left = 1e9f, right = -1e9f;
  for (uint32_t i = 0; narrow && i < count; ++i)
  {
    const float x = BeFloat(base + quads + i * 64), width = BeFloat(base + quads + i * 64 + 8);
    left = std::min({left, x, x + width});
    right = std::max({right, x, x + width});
    narrow = right - left < 900.f;
  }
  const uint32_t declaration = Be32(base + cursor), vertices = Be32(base + cursor + 4);
  __imp__sub_824110F0(ctx, base);
  if (!narrow || !declaration || !vertices)
    return;
  const uint32_t stride = Be16(base + declaration + (base[declaration + 8] + 13) * 2);
  const uint32_t position = vertices + Be16(base + declaration + 26);
  const float centre = (left + right) * 0.5f, design = DesignAspect() / aspect;
  for (uint32_t i = 0; i < count * 4; ++i)
  {
    const uint32_t address = position + i * stride;
    uint8_t *x = rex::memory::GuestPtr<uint8_t *>(base, address);
    PutBeFloat(x, centre + (BeFloat(x) - centre) * design);
  }
}
