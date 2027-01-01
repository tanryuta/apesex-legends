# Code guide

Where everything is, and how to go from "that looked wrong" to a fix.

## One step of the game

The loop is `play()` in `src/game/play.cpp`. Each frame:

1. **Input** (`input.cpp`) reads the mouse and keys. Quick taps are remembered until a step uses them.
2. **Steps.** Real time is spent in equal 1/60 s steps. Each step turns input into a `Command`,
   runs `Session::step` (the rules), then lets `Feedback` and `GameAudio` look at what happened.
3. **Camera** (`camera.cpp`) works out a view between the last two steps, so motion is smooth on
   any monitor. Your own aim always uses the newest mouse reading.
4. **Drawing:** `Scene` draws the world and your hands, then `hud.cpp` draws the interface.

Rules never know about drawing, and drawing never changes the rules. If a bug changes who gets
hit, look in `src/sim`. If it only looks or sounds wrong, look in `src/game`.

## I saw a bug. Which file?

| What is wrong | Look in |
|---|---|
| Walking, jumping, sliding, climbing, ramps, getting caught on something | `sim/movement.cpp`; the numbers are in `MoveTuning`, `movement.hpp` |
| Damage, fire rate, spray, spread, reload, run speed, damage by distance | `sim/weapon.cpp`; see [TUNING.md](TUNING.md) |
| Shots, hits, doors, swapping weapons, the banana | `sim/world.cpp` |
| Turning into a banana, picking one up, dropping it | `World::updateFallen` and `World::tumble`, `sim/world.cpp` |
| Coming back to life, and which bot goes to help | `Match::updateRevives` and `Match::rescueFor`, `sim/match.cpp` |
| The camera after a knock-out | `CameraRig::fallen`, `game/camera.cpp`; when it moves on, `Spectator`, `game/play.cpp` |
| Rounds, score, choosing weapons, the Longshot | `sim/match.cpp`; the numbers are in `MatchConfig`, `match.hpp` |
| Team deathmatch respawns, the search and destroy charge, how each mode ends | `Match::updateRespawns`, `Match::updateCharge`, `Match::checkEnd`, `sim/match.cpp`; rules in [GAME_MODES.md](GAME_MODES.md) |
| What bots do in each mode | `Match::ordersFor`, `sim/match.cpp` |
| The mode cards on the main menu | `ModePicker`, `game/menu.cpp` |
| The sites and the charge, drawn | `Scene::drawCharge`, `game/scene.cpp`; on the HUD, `drawObjective()` in `game/hud.cpp` |
| Something in the wrong place, or a gap in a wall | `sim/map.cpp` |
| Bots: a bad decision | `sim/tactics.cpp` |
| Bots: aiming, choosing a gun, getting stuck | `sim/arena_bot.cpp` |
| Bots: an odd route | `sim/nav.cpp` |
| A key does nothing, or does it twice | `game/input.cpp` |
| Mouse speed, zoom, weapon sway | `game/camera.cpp`, `game/input.cpp` |
| Health bar, ammo, crosshair, loadout menu, kill banner | `game/hud.cpp` |
| What the loadout menu says about a weapon | numbers: `drawDetails()` in `game/hud.cpp`, from the weapon itself; the paragraph: `howItWorks()` beside it |
| Main menu, settings, controls page | `game/menu.cpp`; `game/play.cpp` for what the buttons do |
| Text size, colours, the flat look, headings in capitals, scaling with the window | `game/ui.cpp`, `game/ui.hpp` |
| Damage numbers, hit marker, red edges: when they appear | `game/feedback.cpp` |
| A sound at the wrong time, or missing | `game/game_audio.cpp` |
| How a sound sounds | `game/sound.cpp` |
| Weapon icons, the headshot skull | `game/icons.cpp` |
| A weapon's look, or a monkey's | `game/models.cpp` |
| Sights, zoom, draw animations | `game/viewmodel.cpp` |
| The look of the map: jungle, vines, moss, ivy, doors | `game/level.cpp` |
| Green for your team, red for the other | `teamColour()` in `game/models.cpp` |
| The off-hand on a rope | where it holds: `sim::ropeHandhold()`; first person: `drawRopeHand()` in `game/models.cpp` |
| Light, shadows, fog, sky | `game/gfx.cpp` |

The rest: `main.cpp` opens the window, `options.cpp` reads the command line, `session.cpp` runs a
match or the practice yard behind one interface, `settings.cpp` is the settings file, `debug.cpp`
is the F3 overlay, `pictures.cpp` makes the pictures in the README.

## Finding it

1. **Press F3.** It shows your position, speed, state (ground, sliding, mantling, on a ramp), gun
   timers, each bot's plan and stuck count, and how long a step takes. Take a screenshot.
2. **Write down the seed** from the first lines. `--play --seed 1234` starts the same match: same
   bots, same weapons, same decisions, for as long as you do the same things.
   With `--demo --seed 1234` nobody is playing, so the whole match repeats exactly.
3. **Go there.** `--freeroam` is the map with nobody shooting at you, every gun free. `--practice`
   is a flat yard with ramps.
4. **Watch a bot do it.** `--watch 3` looks through fighter 3's eyes, `--chase 3` from behind.
5. **Count it.** `match_sim 100` prints the worst stuck spots, how rounds end and what kills people.

## Fixing it

1. If it is in the rules, write a test that fails first. The tests are in `tests/`, one file per
   topic, and `tests/helpers.hpp` has what you need to walk a body about.
2. Change the smallest thing that fixes it. Try the number in `MoveTuning`, `weapons()` or
   `MatchConfig` before changing the logic.
3. Then run:

       cmake --build build
       build/bin/tests                run one with: tests -tc="movement: walls*"
       build/bin/match_sim 100        after touching the rules, the map or the bots
       build/bin/match_sim 20 --mode snd    the same, for a mode (tdm or snd)

4. Add a line to `CHANGELOG.md`.

**Example.** Bots kept stopping at (-6, 4). `match_sim` gave the place; F3 there showed "ground",
speed 0, right against the side of the stairs. Stepping off the side of a ramp left your body
overlapping it, and every direction was refused, even away. The test ("stepping off the side of a
ramp doesn't wedge you against it") failed, `moveAxis` got its fix, and together with two fixes
to the bots, getting stuck went from 4.9 times a minute to 0.16.

## Rules to keep

- `src/sim` never includes raylib. That is what lets the tests and simulators run with no window.
- Anything random in the rules comes from the world's or the bot's `Rng`, never `rand()`, or a
  seed stops repeating.
- Rules use `kStep`, never the frame time.
- No rule may depend on the order of the fighters. The west team comes first in every list, so
  "the first one found" quietly favours it.
- Interface positions are in units where the window is 720 tall. Draw with `ui::`, not raylib's
  text functions, or it won't scale.
- A number that someone might tune gets a name and a comment with its unit.
