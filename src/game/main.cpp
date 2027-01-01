// Opens the window, then moves between the main menu and games until the player quits.
// Every other file in this folder does one job; docs/CODE_GUIDE.md says which.
#include <raylib.h>
#include <rlgl.h>

#include "pictures.hpp"
#include "play.hpp"
#include "menu.hpp"
#include "ui.hpp"

namespace {

// The pictures asked for on the command line. Returns true if there were any.
bool savePictures(Scene& scene, const Options& options) {
    if (!options.showcase.empty()) saveCharacters(scene, options.showcase);
    if (!options.guns.empty()) saveWeapons(scene, options.guns);
    if (!options.overview.empty()) saveOverview(scene, options.overview);
    if (!options.vines.empty()) saveVines(scene, options.vines);
    return !options.showcase.empty() || !options.guns.empty() || !options.overview.empty() || !options.vines.empty();
}

void run(Stage& stage, const Options& options, const std::string& settingsFile) {
    // Pictures use the default settings, no sound and no file, so they are the same every run.
    const bool picture = options.shotFrame > 0;
    if (!picture) {
        stage.settings = loadSettings(settingsFile);
        stage.sounds.load();
        applyToDevice(stage.settings);
    }
    // With arguments, go straight to what was asked for. "Main menu" on the pause screen
    // leads to the menu either way.
    Options game = options;
    bool menu = options.menu;
    while (!WindowShouldClose()) {
        if (menu) {
            game = Options{};
            game.seed = static_cast<std::uint64_t>(GetRandomValue(1, 1000000));
            game.shotFile = options.shotFile;
            game.shotFrame = options.shotFrame;
        }
        const bool start = !menu || mainMenu(stage, game);
        if (start && !game.difficultySet) setDifficulty(game.config, stage.settings.difficulty);
        menu = start && play(stage, game);
        if (!picture) saveSettings(stage.settings, settingsFile);
        if (!menu) break;
    }
    stage.sounds.unload();
}

}  // namespace

int main(int argc, char** argv) {
    const Options options = parseOptions(argc, argv);
    if (!options.sounds.empty()) {
        Sounds::exportAll(options.sounds.c_str());
        return 0;
    }

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 720, "APEx ARENA");
    SetWindowMinSize(960, 540);
    SetExitKey(KEY_NULL);  // Esc opens and closes menus; it must not quit the game
    rlDisableBackfaceCulling();

    Stage stage;
    ui::load();
    stage.scene.load();
    if (!savePictures(stage.scene, options)) run(stage, options, std::string(GetApplicationDirectory()) + "settings.cfg");
    stage.scene.unload();
    ui::unload();
    CloseWindow();
}
