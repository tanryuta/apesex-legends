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

namespace {
constexpr float kCapsSpacing = 0.14f;  // of the size, between letters of a heading

void draw(const std::string& s, float x, float y, float size, float spacing, Color c) {
    const float drop = std::max(1.0f, size * 0.05f);
    const Color shadow{0, 0, 0, static_cast<unsigned char>(c.a * 0.55f)};
    DrawTextEx(gFont, s.c_str(), {x + drop, y + drop}, size, spacing, shadow);
    DrawTextEx(gFont, s.c_str(), {x, y}, size, spacing, c);
}

std::string upper(std::string s) {
    for (char& ch : s)
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    return s;
}
}  // namespace

void text(const std::string& s, float x, float y, float size, Color c, Align align) {
    if (align != Align::Left) x -= textWidth(s, size) * (align == Align::Centre ? 0.5f : 1.0f);
    draw(s, x, y, size, size * 0.02f, c);
}

float capsWidth(const std::string& s, float size) {
    return MeasureTextEx(gFont, upper(s).c_str(), size, size * kCapsSpacing).x;
}

void caps(const std::string& s, float x, float y, float size, Color c, Align align) {
    if (align != Align::Left) x -= capsWidth(s, size) * (align == Align::Centre ? 0.5f : 1.0f);
    draw(upper(s), x, y, size, size * kCapsSpacing, c);
}

float paragraph(const std::string& s, float x, float y, float w, float size, Color c) {
    std::string line, word;
    const auto flush = [&] {
        text(line, x, y, size, c);
        y += size * 1.3f;
        line.clear();
    };
    for (std::size_t i = 0; i <= s.size(); ++i) {
        if (i < s.size() && s[i] != ' ') {
            word += s[i];
            continue;
        }
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(tryLine, size) > w) {
            flush();
            line = word;
        } else {
            line = tryLine;
        }
        word.clear();
    }
    if (!line.empty()) flush();
    return y;
}

void panel(float x, float y, float w, float h, Color c) { DrawRectangleRec({x, y, w, h}, c); }

void cutPanel(float x, float y, float w, float h, Color c, float cut) {
    cut = std::min(cut, std::min(w, h));
    DrawRectangleRec({x, y + cut, w, h - cut}, c);
    DrawRectangleRec({x, y, w - cut, cut}, c);
    DrawTriangle({x + w - cut, y}, {x + w - cut, y + cut}, {x + w, y + cut}, c);
}

void frame(float x, float y, float w, float h, Color c, float thickness) { DrawRectangleLinesEx({x, y, w, h}, thickness, c); }

void rule(float x, float y, float w, Color c) { DrawRectangleRec({x, y, w, 1}, c); }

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
