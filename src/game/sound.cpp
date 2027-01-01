#include "sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace {

constexpr int kRate = 44100;

// A short sound, written one sample at a time by `f(t)` for t in seconds, from -1 to 1.
Wave synth(float seconds, const std::function<float(float)>& f) {
    const int n = static_cast<int>(seconds * kRate);
    auto* data = static_cast<std::int16_t*>(MemAlloc(static_cast<unsigned>(n * 2)));
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / kRate;
        data[i] = static_cast<std::int16_t>(std::clamp(f(t), -1.0f, 1.0f) * 30000);
    }
    Wave w{};
    w.frameCount = static_cast<unsigned>(n);
    w.sampleRate = kRate;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = data;
    return w;
}

// White noise from a fixed seed, so the sounds are the same every run.
struct Noise {
    sim::Rng rng{12345};
    float last = 0;
    float white() { return rng.unit() * 2 - 1; }
    // Noise with the highs taken off: `k` near 0 is dull, near 1 is bright.
    float dull(float k) { return last += (white() - last) * k; }
};

float sine(float hz, float t) { return std::sin(2 * sim::kPi * hz * t); }
float decay(float t, float rate) { return std::exp(-t * rate); }

Wave make(Sfx s) {
    Noise n;
    switch (s) {
    case Sfx::Carbine:  // a crack, a thump and a short tail
        return synth(0.32f, [n](float t) mutable {
            return 0.7f * n.dull(0.55f) * decay(t, 26) + 0.55f * sine(85 - 60 * t, t) * decay(t, 18) +
                   0.15f * n.dull(0.08f) * decay(t, 7);
        });
    case Sfx::Smg:  // suppressed: duller and shorter
        return synth(0.14f, [n](float t) mutable {
            return 0.75f * n.dull(0.22f) * decay(t, 45) + 0.45f * sine(140, t) * decay(t, 40);
        });
    case Sfx::Scatter:  // a wide boom, then the pump racking twice
        return synth(0.62f, [n](float t) mutable {
            float v = 0.85f * n.dull(0.7f) * decay(t, 14) + 0.6f * sine(60 - 30 * t, t) * decay(t, 10);
            for (const float at : {0.4f, 0.48f})
                if (t > at) v += 0.35f * n.dull(0.4f) * decay(t - at, 90);
            return v;
        });
    case Sfx::Longshot:  // a hard crack and a long rolling echo
        return synth(1.1f, [n](float t) mutable {
            return 0.9f * n.dull(0.85f) * decay(t, 30) + 0.5f * sine(48 - 20 * t, t) * decay(t, 6) +
                   0.22f * n.dull(0.05f) * decay(t, 3.2f) * (0.6f + 0.4f * sine(3, t));
        });
    case Sfx::Hit:
        return synth(0.06f, [](float t) { return 0.5f * sine(1900, t) * decay(t, 70); });
    case Sfx::Headshot:
        return synth(0.18f, [](float t) {
            return 0.45f * (sine(2400, t) + 0.6f * sine(3600, t)) * decay(t, 22);
        });
    case Sfx::Kill:  // a bright chime of three quick rising notes, ringing like a small bell
        return synth(0.75f, [](float t) {
            const float notes[] = {1046.5f, 1318.5f, 1568.0f};  // C, E, G
            float v = 0;
            for (int i = 0; i < 3; ++i) {
                const float at = 0.055f * static_cast<float>(i);
                if (t < at) break;
                const float u = t - at, hz = notes[i];
                // A bell: the note, a quieter octave and a slightly sharp partial that shimmers.
                v += (0.3f * sine(hz, u) + 0.12f * sine(hz * 2, u) + 0.06f * sine(hz * 2.76f, u)) *
                     decay(u, i == 2 ? 5.0f : 14.0f) * std::min(1.0f, u * 400);
            }
            return v;
        });
    case Sfx::Step:
        return synth(0.07f, [n](float t) mutable { return 0.45f * n.dull(0.12f) * decay(t, 60); });
    case Sfx::Jump:
        return synth(0.12f, [n](float t) mutable { return 0.25f * n.dull(0.05f + t * 2) * decay(t, 20); });
    case Sfx::Land:
        return synth(0.18f, [n](float t) mutable {
            return 0.6f * n.dull(0.06f) * decay(t, 25) + 0.4f * sine(70, t) * decay(t, 30);
        });
    case Sfx::Door:  // a creak rising, then a knock
        return synth(0.38f, [](float t) {
            const float creak = 0.22f * sine(260 + 400 * t, t) * (0.6f + 0.4f * sine(31, t)) * decay(t, 5);
            const float knock = t > 0.28f ? 0.6f * sine(110, t) * decay(t - 0.28f, 40) : 0;
            return creak + knock;
        });
    case Sfx::Rope:  // the zip of a pulley
        return synth(0.45f, [n](float t) mutable {
            return 0.3f * n.dull(0.3f) * sine(18, t) * (1 - t / 0.45f) + 0.15f * sine(500 + 900 * t, t) * decay(t, 6);
        });
    case Sfx::Tech:  // a rising swish
        return synth(0.3f, [](float t) { return 0.3f * sine(500 + 1500 * t, t) * std::sin(sim::kPi * t / 0.3f); });
    case Sfx::RoundStart:
        return synth(0.7f, [](float t) {
            const float hz = t < 0.25f ? 440 : 660;
            return 0.35f * (sine(hz, t) + 0.3f * sine(hz * 2, t)) * decay(std::fmod(t, 0.25f), 3);
        });
    case Sfx::RoundWon:
        return synth(0.9f, [](float t) {
            const float notes[] = {523, 659, 784, 1047};
            const int i = std::min(3, static_cast<int>(t / 0.15f));
            return 0.35f * sine(notes[i], t) * decay(t - 0.15f * static_cast<float>(i), 4);
        });
    case Sfx::RoundLost:
        return synth(0.9f, [](float t) {
            const float notes[] = {392, 330, 262};
            const int i = std::min(2, static_cast<int>(t / 0.2f));
            return 0.35f * sine(notes[i], t) * decay(t - 0.2f * static_cast<float>(i), 4);
        });
    case Sfx::Equip:  // cloth, then a click as it settles
        return synth(0.3f, [n](float t) mutable {
            const float click = t > 0.2f ? 0.5f * n.dull(0.7f) * decay(t - 0.2f, 120) : 0;
            return 0.22f * n.dull(0.12f) * std::sin(sim::kPi * std::min(1.0f, t / 0.2f)) + click;
        });
    case Sfx::Rack:  // the same, with the pump going back and forward
        return synth(0.66f, [n](float t) mutable {
            float v = 0.25f * n.dull(0.1f) * std::sin(sim::kPi * std::min(1.0f, t / 0.3f));
            for (const float at : {0.38f, 0.52f})
                if (t > at) v += 0.45f * n.dull(0.45f) * decay(t - at, 70);
            return v;
        });
    case Sfx::Spin:  // whooshes that slow down, one each half turn, and a soft catch
        return synth(0.8f, [n](float t) mutable {
            const float turn = 1 - std::pow(1 - std::min(1.0f, t / 0.7f), 3.0f);
            const float whoosh = std::pow(std::fabs(std::sin(2 * sim::kPi * turn)), 2.0f) * (1 - turn * 0.8f);
            const float caught = t > 0.64f ? 0.4f * sine(150, t) * decay(t - 0.64f, 45) : 0;
            return 0.5f * n.dull(0.18f) * whoosh + caught;
        });
    case Sfx::Swing:
        return synth(0.22f, [n](float t) mutable { return 0.5f * n.dull(0.1f + t) * std::pow(std::sin(sim::kPi * t / 0.22f), 2.0f); });
    case Sfx::Splat:  // a ripe thud
        return synth(0.2f, [n](float t) mutable {
            return 0.6f * n.dull(0.1f) * decay(t, 28) + 0.5f * sine(180 - 500 * t, t) * decay(t, 24);
        });
    case Sfx::Peashooter:  // a light, snappy pop
        return synth(0.18f, [n](float t) mutable {
            return 0.6f * n.dull(0.6f) * decay(t, 45) + 0.35f * sine(180 - 120 * t, t) * decay(t, 30);
        });
    case Sfx::SawnOff:  // two barrels' worth of boom, rougher than the Scattergun, no pump
        return synth(0.5f, [n](float t) mutable {
            return 0.95f * n.dull(0.8f) * decay(t, 12) + 0.7f * sine(50 - 25 * t, t) * decay(t, 9);
        });
    case Sfx::HandCannon:  // a heavy crack with a ringing tail
        return synth(0.7f, [n](float t) mutable {
            return 0.9f * n.dull(0.75f) * decay(t, 24) + 0.6f * sine(70 - 40 * t, t) * decay(t, 10) +
                   0.12f * sine(2200, t) * decay(t, 18);
        });
    case Sfx::Choose:  // two soft clicks, like a latch
        return synth(0.16f, [](float t) {
            const float a = 0.4f * sine(1500, t) * decay(t, 80);
            const float b = t > 0.07f ? 0.4f * sine(2000, t) * decay(t - 0.07f, 80) : 0;
            return a + b;
        });
    case Sfx::Hurt:  // a dull knock you feel more than hear, and different from your own hits
        return synth(0.16f, [n](float t) mutable {
            return 0.7f * sine(120 - 260 * t, t) * decay(t, 22) + 0.35f * n.dull(0.15f) * decay(t, 40);
        });
    case Sfx::DoorBreak:  // a crack, then pieces landing
        return synth(0.6f, [n](float t) mutable {
            float v = 0.9f * n.dull(0.5f) * decay(t, 20) + 0.5f * sine(95 - 60 * t, t) * decay(t, 14);
            for (const float at : {0.16f, 0.25f, 0.37f})
                if (t > at) v += 0.35f * n.dull(0.3f) * decay(t - at, 60);
            return v;
        });
    case Sfx::Pop:  // a cork, then a soft bounce
        return synth(0.42f, [n](float t) mutable {
            const float bounce = t > 0.24f ? 0.35f * sine(150, t) * decay(t - 0.24f, 30) : 0;
            return 0.6f * sine(260 + 900 * t, t) * decay(t, 24) + 0.25f * n.dull(0.3f) * decay(t, 50) + bounce;
        });
    case Sfx::PickUp:  // two quick notes up
        return synth(0.22f, [](float t) {
            return 0.35f * sine(440, t) * decay(t, 22) + (t > 0.08f ? 0.35f * sine(660, t) * decay(t - 0.08f, 20) : 0);
        });
    case Sfx::Revive:  // a rising chord
        return synth(0.9f, [](float t) {
            float v = 0;
            const float notes[] = {392, 494, 587, 784};
            for (int i = 0; i < 4; ++i)
                if (const float at = 0.09f * static_cast<float>(i); t > at) v += 0.24f * sine(notes[i], t) * decay(t - at, 5);
            return v;
        });
    case Sfx::Beep:  // the charge's tick: a short, bright blip
        return synth(0.09f, [](float t) { return 0.35f * sine(1760, t) * decay(t, 45); });
    case Sfx::Planted:  // a latch, then two notes stepping down
        return synth(0.7f, [n](float t) mutable {
            float v = 0.5f * n.dull(0.4f) * decay(t, 90);
            if (t > 0.12f) v += 0.32f * sine(880, t) * decay(t - 0.12f, 9);
            if (t > 0.3f) v += 0.32f * sine(587, t) * decay(t - 0.3f, 7);
            return v;
        });
    case Sfx::Defused:  // the charge winding down: a falling tone and a soft click
        return synth(0.8f, [](float t) {
            return 0.3f * sine(900 - 700 * t, t) * decay(t, 4) + (t > 0.55f ? 0.35f * sine(2400, t) * decay(t - 0.55f, 90) : 0);
        });
    case Sfx::Blast:  // a deep boom and a long rumble
        return synth(2.2f, [n](float t) mutable {
            return 0.9f * n.dull(0.6f) * decay(t, 3.5f) + 0.8f * sine(48 - 18 * t, t) * decay(t, 2.2f);
        });
    case Sfx::Count:
        break;
    }
    return synth(0.01f, [](float) { return 0.0f; });
}

}  // namespace

void Sounds::load() {
    InitAudioDevice();
    ready_ = IsAudioDeviceReady();
    if (!ready_) return;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        Wave w = make(static_cast<Sfx>(i));
        Sound first = LoadSoundFromWave(w);
        UnloadWave(w);
        voices_[i].push_back(first);
        for (int k = 1; k < kVoices; ++k) voices_[i].push_back(LoadSoundAlias(first));
    }
}

void Sounds::unload() {
    if (!ready_) return;
    for (auto& v : voices_) {
        for (std::size_t k = 1; k < v.size(); ++k) UnloadSoundAlias(v[k]);
        if (!v.empty()) UnloadSound(v[0]);
        v.clear();
    }
    CloseAudioDevice();
    ready_ = false;
}

Sfx shotSound(int gun) {
    static const Sfx sounds[] = {Sfx::Carbine,    Sfx::Smg,     Sfx::Scatter,    Sfx::Longshot,
                                 Sfx::Peashooter, Sfx::SawnOff, Sfx::HandCannon, Sfx::Swing};
    return sounds[std::clamp(gun, 0, sim::kWeaponCount - 1)];
}

Sfx drawSound(int gun) {
    return gun == sim::kBanana ? Sfx::Spin : gun == sim::kScattergun ? Sfx::Rack : Sfx::Equip;
}

namespace {
// Hit, kill and round sounds follow the interface slider; everything else, the effects one.
bool isInterface(Sfx s) {
    return s == Sfx::Hit || s == Sfx::Headshot || s == Sfx::Kill || s == Sfx::Hurt || s == Sfx::Tech ||
           s == Sfx::RoundStart || s == Sfx::RoundWon || s == Sfx::RoundLost || s == Sfx::Choose || s == Sfx::Revive ||
           s == Sfx::Planted || s == Sfx::Defused;
}
}  // namespace

void Sounds::play(Sfx s, float volume, float pitch) {
    if (!ready_) return;
    volume *= isInterface(s) ? interfaceVolume : effectsVolume;
    const auto i = static_cast<std::size_t>(s);
    Sound& voice = voices_[i][static_cast<std::size_t>(next_[i]++ % kVoices)];
    SetSoundVolume(voice, std::clamp(volume, 0.0f, 1.0f));
    SetSoundPitch(voice, pitch);
    SetSoundPan(voice, 0.5f);
    PlaySound(voice);
}

void Sounds::playAt(Sfx s, sim::Vec3 where, sim::Vec3 listener, float listenerYaw, float volume) {
    if (!ready_) return;
    const sim::Vec3 to = where - listener;
    const float distance = sim::length(to);
    const float loud = volume * (isInterface(s) ? interfaceVolume : effectsVolume) / (1 + distance / 12);
    if (loud < 0.02f) return;
    // raylib's pan: 1 is fully left, 0 fully right.
    const float side = sim::dot(sim::normalize(sim::horizontal(to)), sim::rightFrom(listenerYaw));
    const auto i = static_cast<std::size_t>(s);
    Sound& voice = voices_[i][static_cast<std::size_t>(next_[i]++ % kVoices)];
    SetSoundVolume(voice, std::clamp(loud, 0.0f, 1.0f));
    SetSoundPitch(voice, 1);
    SetSoundPan(voice, 0.5f - 0.4f * side);
    PlaySound(voice);
}

void Sounds::exportAll(const char* folder) {
    static const char* names[] = {"carbine", "smg", "scattergun", "longshot", "hit", "headshot", "kill", "step", "jump", "land",
                                  "door", "rope", "tech", "round_start", "round_won", "round_lost", "equip", "rack", "spin", "swing", "splat",
                                  "peashooter", "sawn_off", "hand_cannon", "choose", "hurt", "door_break", "pop", "pick_up", "revive",
                                  "beep", "planted", "defused", "blast"};
    for (std::size_t i = 0; i < static_cast<std::size_t>(Sfx::Count); ++i) {
        Wave w = make(static_cast<Sfx>(i));
        ExportWave(w, TextFormat("%s/%s.wav", folder, names[i]));
        UnloadWave(w);
    }
}
