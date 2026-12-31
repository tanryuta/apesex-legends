#include "ui.hpp"

#include <algorithm>

#include "font_data.hpp"

namespace ui {
namespace {
constexpr int kAtlasSize = 72;  // drawn this big once, then scaled: sharp up to 4K
Font gFont{};

float scale() { return static_cast<float>(std::max(1, GetScreenHeight())) / height(); }
}  // namespace

void load() {
    gFont = LoadFontFromMemory(".ttf", kFontData, static_cast<int>(sizeof kFontData), kAtlasSize, nullptr, 0);
    GenTextureMipmaps(&gFont.texture);
    SetTextureFilter(gFont.texture, TEXTURE_FILTER_TRILINEAR);
}

void unload() { UnloadFont(gFont); }

void begin() {
    Camera2D camera{};
    camera.zoom = scale();
    BeginMode2D(camera);
}
void end() { EndMode2D(); }

float width() { return static_cast<float>(GetScreenWidth()) / scale(); }
Vector2 fromScreen(Vector2 p) { return {p.x / scale(), p.y / scale()}; }
Vector2 mouse() { return fromScreen(GetMousePosition()); }

float textWidth(const std::string& s, float size) { return MeasureTextEx(gFont, s.c_str(), size, size * 0.02f).x; }

void text(const std::string& s, float x, float y, float size, Color c, Align align) {
    if (align != Align::Left) x -= textWidth(s, size) * (align == Align::Centre ? 0.5f : 1.0f);
    const float drop = std::max(1.0f, size * 0.05f);
    const Color shadow{0, 0, 0, static_cast<unsigned char>(c.a * 0.55f)};
    DrawTextEx(gFont, s.c_str(), {x + drop, y + drop}, size, size * 0.02f, shadow);
    DrawTextEx(gFont, s.c_str(), {x, y}, size, size * 0.02f, c);
}

void panel(float x, float y, float w, float h, Color c) {
    // The corner radius is the same on every panel, whatever its size.
    DrawRectangleRounded({x, y, w, h}, std::min(1.0f, 12 / std::min(w, h)), 6, c);
}

void label(const std::string& s, float x, float y, float size, Color c, Align align) {
    const float w = textWidth(s, size), pad = size * 0.45f;
    const float left = align == Align::Left ? x : align == Align::Centre ? x - w / 2 : x - w;
    panel(left - pad, y - size * 0.1f, w + 2 * pad, size * 1.25f, fade(kPanel, static_cast<float>(c.a) / 255));
    text(s, left, y, size, c);
}

void bar(float x, float y, float w, float h, float fraction, Color c) {
    DrawRectangleRec({x, y, w * std::clamp(fraction, 0.0f, 1.0f), h}, c);
}

Color fade(Color c, float amount) {
    c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(amount, 0.0f, 1.0f));
    return c;
}

}  // namespace ui
