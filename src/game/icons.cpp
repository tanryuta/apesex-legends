#include "icons.hpp"

#include <algorithm>

#include "models.hpp"

namespace {

// Drawn 420 by 300, with the bullet going left to right through the temples.
void drawSkull() {
    const Color bone{244, 244, 240, 255}, hole{22, 20, 24, 255}, brass{255, 196, 72, 255}, copper{226, 128, 58, 255};
    // The back of the bullet, still going in, and its nose, coming out.
    DrawRectangleRounded({18, 92, 120, 48}, 0.25f, 8, brass);
    DrawRectangleRec({40, 92, 10, 48}, copper);
    DrawRectangleRec({290, 92, 48, 48}, copper);
    DrawEllipse(338, 116, 62, 24, copper);

    // The head: a round top, cheekbones, and a narrower jaw with teeth.
    DrawEllipse(210, 122, 104, 100, bone);
    DrawRectangleRounded({128, 128, 164, 82}, 0.5f, 12, bone);
    DrawRectangleRounded({152, 180, 116, 92}, 0.3f, 12, bone);
    for (const float x : {178.0f, 207.0f, 236.0f}) DrawRectangleRec({x, 226, 7, 46}, hole);
    DrawEllipse(170, 148, 28, 30, hole);
    DrawEllipse(250, 148, 28, 30, hole);
    DrawTriangle({210, 174}, {194, 206}, {226, 206}, hole);

    // Cracks where it came out.
    DrawLineEx({306, 96}, {276, 72}, 8, hole);
    DrawLineEx({276, 72}, {280, 50}, 7, hole);
    DrawLineEx({276, 72}, {252, 74}, 6, hole);
}

}  // namespace

void Icons::load(gfx::Kit& kit) {
    // Where the middle of each weapon is from its grip, and how wide a view takes it all in,
    // in metres.
    struct Framing { float x, y, span; };
    static const Framing framing[] = {{0.165f, -0.03f, 1.18f}, {0.05f, -0.02f, 0.82f}, {0.1f, -0.01f, 1.06f}, {0.3f, -0.005f, 1.52f},
                                      {0.08f, -0.03f, 0.58f},  {0.14f, -0.03f, 0.58f}, {0.105f, -0.01f, 0.7f}, {0.1f, 0.09f, 0.62f}};
    for (int gun = 0; gun < sim::kWeaponCount; ++gun) {
        Icon& icon = weapons_[static_cast<std::size_t>(gun)];
        icon.picture = LoadRenderTexture(960, 360);
        const Framing& fr = framing[gun];
        Camera3D camera{};
        camera.projection = CAMERA_ORTHOGRAPHIC;
        camera.fovy = fr.span * 360.0f / 960.0f;  // an orthographic view's height, in metres
        camera.position = {fr.x, fr.y, 3};
        camera.target = {fr.x, fr.y, 0};
        camera.up = {0, 1, 0};
        BeginTextureMode(icon.picture);
        ClearBackground(BLANK);
        BeginMode3D(camera);
        kit.begin({fr.x + 0.6f, fr.y + 0.8f, 3}, BLANK, 0);
        models::drawGun(kit, gun, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0, true);
        EndMode3D();
        EndTextureMode();
        finish(icon, true);
    }
    headshot_.picture = LoadRenderTexture(420, 300);
    BeginTextureMode(headshot_.picture);
    ClearBackground(BLANK);
    drawSkull();
    EndTextureMode();
    finish(headshot_, false);
}

void Icons::unload() {
    for (Icon& icon : weapons_) UnloadRenderTexture(icon.picture);
    UnloadRenderTexture(headshot_.picture);
}

void Icons::finish(Icon& icon, bool brighten) {
    Image image = LoadImageFromTexture(icon.picture.texture);
    if (brighten) {
        // Weapon models come out mid-grey, which is too dull for a small picture on a dark
        // panel. Lift everything towards white, keeping some shading.
        auto* pixels = static_cast<Color*>(image.data);
        const auto lift = [](unsigned char v) { return static_cast<unsigned char>(150 + v * 105 / 255); };
        for (int i = 0; i < image.width * image.height; ++i)
            if (pixels[i].a > 0) pixels[i] = {lift(pixels[i].r), lift(pixels[i].g), lift(pixels[i].b), pixels[i].a};
        UpdateTexture(icon.picture.texture, image.data);
    }
    icon.used = GetImageAlphaBorder(image, 0.05f);
    UnloadImage(image);
    // Shrinking through mipmaps is what smooths the edges.
    GenTextureMipmaps(&icon.picture.texture);
    SetTextureFilter(icon.picture.texture, TEXTURE_FILTER_TRILINEAR);
}

Vector2 Icons::fit(const Icon& icon, float width, float height) {
    const float scale = std::min(width / icon.used.width, height / icon.used.height);
    return {icon.used.width * scale, icon.used.height * scale};
}

void Icons::draw(const Icon& icon, Rectangle box, Color tint) {
    const Vector2 size = fit(icon, box.width, box.height);
    // Render textures come out upside down, hence the negative height.
    const Rectangle from{icon.used.x, icon.used.y, icon.used.width, -icon.used.height};
    DrawTexturePro(icon.picture.texture, from, {box.x + (box.width - size.x) / 2, box.y + (box.height - size.y) / 2, size.x, size.y},
                   {0, 0}, 0, tint);
}
