// The settings file.
#include "helpers.hpp"
#include "../src/game/settings.hpp"

TEST_CASE("settings: saving and loading gives the same settings back") {
    Settings s;
    s.sensitivity = 1.35f;
    s.fov = 104;
    s.volume = 0.25f;
    s.difficulty = 2;
    s.fullscreen = true;
    s.help = true;
    s.effectsVolume = 0.4f;
    s.interfaceVolume = 0.65f;
    s.keys[static_cast<std::size_t>(Action::Jump)] = 70;  // F
    s.keys[static_cast<std::size_t>(Action::BuyMenu)] = 0;  // unbound
    CHECK(fromText(toText(s)) == s);
}

TEST_CASE("settings: an older file without key bindings keeps the default keys") {
    const Settings s = fromText("sensitivity = 1.5\nvolume = 0.5\n");
    CHECK(s.keys == defaultKeys());
    CHECK(s.effectsVolume == 1);
    CHECK(fromText("key_jump = 99999\n").key(Action::Jump) == 0);  // nonsense is unbound, not a crash
}

TEST_CASE("settings: a damaged file falls back to safe values") {
    CHECK(fromText("") == Settings{});
    CHECK(fromText("sensitivity = banana\nnonsense\n\nfuture_option = 3\n") == Settings{});
    const Settings s = fromText("fov = 9999\nvolume = -4\ndifficulty = 1e30\nsensitivity = 0\n");
    CHECK(s.fov == 110);
    CHECK(s.volume == 0);
    CHECK(s.difficulty == 2);
    CHECK(s.sensitivity == Approx(0.2f));
}
