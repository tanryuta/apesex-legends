#pragma once
// Sound effects, synthesised when the game starts: no audio files to ship. Each effect has
// a few voices so that rapid fire can overlap, and sounds from other fighters are panned
// and quietened with distance. If the machine has no audio device, every call does nothing.
#include <raylib.h>

#include <array>
#include <vector>

#include "../sim/weapon.hpp"

enum class Sfx {
    Carbine, Smg, Scatter, Longshot, Hit, Headshot, Kill, Step, Jump, Land, Door, Rope, Tech, RoundStart, RoundWon, RoundLost, Equip, Rack, Spin, Swing, Splat,
    Peashooter, SawnOff, HandCannon, Choose, Hurt, DoorBreak, Pop, PickUp, Revive,
    Beep, Planted, Defused, Blast, Count
};

// The sound a weapon makes when fired, and when drawn.
Sfx shotSound(int gun);
Sfx drawSound(int gun);

class Sounds {
public:
    void load();
    void unload();
    // Plays an effect. With a position, it is quieter further from the listener and panned
    // to the side it came from.
    void play(Sfx s, float volume = 1, float pitch = 1);
    void playAt(Sfx s, sim::Vec3 where, sim::Vec3 listener, float listenerYaw, float volume = 1);
    // Writes every effect to a WAV file in `folder`, to listen to or edit. Needs no device.
    static void exportAll(const char* folder);

    // The two volume sliders under the master volume, 0 to 1 each.
    float effectsVolume = 1, interfaceVolume = 1;

private:
    static constexpr int kVoices = 8;
    bool ready_ = false;
    std::array<std::vector<Sound>, static_cast<std::size_t>(Sfx::Count)> voices_;
    std::array<int, static_cast<std::size_t>(Sfx::Count)> next_{};
};
