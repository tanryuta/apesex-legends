# Changelog

Newest first. "Measured" numbers come from `match_sim`, which plays bots against bots.

## Unreleased: three game modes, Apex Legends movement, a flatter look

- **Three modes**, picked from cards when you press Play (or Watch the bots), or with `--mode`:
  Arena as before; **team deathmatch**, first to 50 knockouts with 4-second respawns, a 2-second
  spawn guard and loadout changes in your spawn room; and **search and destroy**, with a charge
  to plant on site A or B (4 s), a 40 s fuse, a 7 s defuse, sides swapping after 4 rounds, first
  to 5. Rules: [docs/GAME_MODES.md](docs/GAME_MODES.md). Bots play all three.
- **Apex Legends movement speeds**, from its published velocities at an inch a unit: walk
  4.41 m/s, sprint 6.60, crouch 2.03 (was 4.8, 7.2, 2.4), jump 7.24 m/s up with gravity
  19.05 m/s² (was 5.6 and 15: jumps are 1.38 m high, with the same time in the air), slide boost
  3.81 m/s to at most 10.16 (was 2.5 and 10), climbing 5.72 m/s (was 4.5), wall bounces between
  8.89 and 12.29 m/s. The banana's 1.15 already matched Apex's holstered speed. Gravity is an
  estimate. Every figure and its source: [docs/TUNING.md](docs/TUNING.md).
- **Superglide**: jump and crouch together at the top of a climb to launch over at 13.72 m/s.
- **Sights take time to raise** (`adsSeconds`, 0.16 to 0.38 s by weapon, estimates), with the
  hip-fire cone closing as they come up; the camera zooms from the same value. **Being hit flinches
  your view** up a little. No damage, fire rate, recoil or falloff number changed.
- **A new look**, inspired by tactical shooters and drawn from scratch: flat, square panels, cream
  text, thin rules, capital headings with wide spacing, banana yellow for yours. The main menu is a
  column on the left; the top bar is a clock box between two score boxes with a square per fighter.
  Kill feed rows carry the killer's team colour, the scoreboard has a band and the mode, the round
  banner sits between thin rules.
- The sites are painted on the ground with posts at the corners, and marked on screen with their
  distance. The charge is a banded case with a light that blinks faster as the fuse runs down, with
  new sounds for its tick, the plant, the defuse and the blast.
- Bots slide-hop at 90% of sprint speed instead of a fixed 6.5 m/s, so they still do it at the new
  speeds.
- Measured: Arena 40 bot matches, 20 to 20, rounds 122 to 116 (main: 20 to 20, 114 to 115); time
  to kill 2.43 s (main 2.45 s). Search and destroy 20 matches, rounds 86 to 80.
- Tests: 30 new, for every mode rule, the Apex speeds, the superglide, wall bounce speeds, raising
  a sight and flinch. Two movement tests were changed for the new speeds: a 3 m ledge is now in reach
  (a 3.5 m one is not), and walking up the practice ramp takes 2.6 s instead of 2.2.
- Not yet seen running: the game was built and tested with no display.

## Unreleased: a jungle Bananaworks, green and red teams, a hand on the vine

- **Bananaworks is overgrown.** Jungle earth underfoot, moss on the stone, ivy down the Packhouse
  walls, palm thatch on the roof, faded and rusted containers, timber stairs and parapets, and a
  wall of leaves for a fence. Outside it: rainforest trees with buttress roots and hanging lianas,
  palms and banana plants. The sky and its light are a humid, greener haze.
- **The ropes are vines**: two twisted woody strands with leaves, roots at the foot and a knot
  round a beam at the top. Leaves right by your face bend out of the way while you climb.
- **Your team is green, the other team red**, everywhere: vests and headbands, wristbands, the
  score, the kill feed, the scoreboard, tracers and the revive marks. It is about sides, so it
  stays right if you play on the other team.
- **Your off-hand holds the vine.** Grab a rope and your free hand lets go of the gun, reaches up
  and closes round it near the top of your view, shifting its grip as you climb; the gun, now in
  one hand, cants over a little. You can still aim and shoot. Other monkeys on a rope hold it too.
- **The SMG and the Scattergun aim through plain iron sights**: the rings round their rear sights
  are gone, replaced by open notches, so nothing circles the view. Zoom and where shots go are
  unchanged.
- Nothing solid moved: no collision, route, weapon or tuning number changed.
- Options, for pictures: `--vines F.png`, `--onrope`, `--look YAW PITCH`.

## Unreleased: APEx ARENA, and bananas that come back

- **The game is now called APEx ARENA.** The program is `ApexArena.exe` (`apex_arena` on Linux).
- **Knocked out, you turn into a banana** that is thrown, bounces and settles where you fell. The
  camera rises out of your eyes and circles it before moving on to a teammate, and every jump between
  views now opens out of black.
- **Teammates can bring you back.** Banana in hand, hold E for 0.5 s to pick yours up, carry it to your
  team's spawn, and stay there for 3 s. You return with full health. Drawing a gun or being knocked out
  drops it.
- Your team's bananas are marked through walls. Rings show a pick-up and a revive as they happen, and
  while you are out a line says who has you.
- Bots rescue each other, and you.
- Bots dropping through a hatch no longer grab the edge and climb back out, and they find their way
  round an open door from either side.
- Numbers to tune: `ReviveRules` in `src/sim/world.hpp`, listed in `docs/TUNING.md`.

## Unreleased: a new loadout menu

- **The loadout menu is a grid of weapon tiles**, one column for sidearms and one for primaries,
  with the banana in a strip underneath. The one-line descriptions on each card are gone.
- **Pointing at a tile explains the weapon** in a panel on the right: its kind and firing mode,
  bars for damage, fire rate, range and mobility, shots to knock out (body and head), full-damage
  distance, magazine and reload, and a short paragraph on how to use it. With nothing under the
  cursor it shows your primary. The numbers come from `WeaponDef`, so tuning a weapon updates
  them; only the paragraph is written by hand, in `howItWorks()` in `hud.cpp`.
- Option: `--hover N` shows weapon N's panel as if the cursor were on it, for pictures.
- No weapon numbers changed.

## Unreleased: falloff, run speeds and free weapons

Every number is in `docs/TUNING.md`.

- **Damage drops with distance.** Distances are shares of the arena's 76 m length, chosen from where
  hits land in `match_sim`. This was Exercise 2 in the learning path.
- Doors get the same falloff, so shots from far away take longer to break one.
- **One banana swing breaks a door,** with a crash and splinters. It used to take three.
- **What you hold sets how fast you run,** from 1.15x with the banana to 0.85x with the Longshot. While
  switching you move at the slower of the two speeds.
- **Weapons are free.** Credits, prices, selling and the kill reward are gone. You keep your loadout
  between rounds, even after being knocked out, and when you play again.
- **One primary, one secondary and the banana, never more.** The Longshot used to be a fourth weapon on
  key 4. Now it takes your primary's place, on key 1, until it is empty.
- **Icons in place of weapon names** in the kill feed and the bottom right of the screen. A skull with a
  bullet through it marks a headshot.
- The loadout menu shows each weapon's run speed and full-damage distance.
- Options: `--pick N` replaces `--buy N`, `--nomenu` replaces `--nobuy`, and `--credits` is gone.
- `match_sim` prints how far away hits land.

## Unreleased: arena shooter clean-up

### Removed
- **The capture zone**, everywhere: rules, bots, interface, map plan, simulator options and tests.
  A round now ends when a team is out, or after 90 s, when the team with more health left wins.
- The older bots, the `--versus`, `--old` and `--zone` options that compared them, and the CI step
  that ran them.
- The Loadout page in the main menu. You choose before each round now.
- The Coconut Club. The banana was already the melee weapon, so there were two.

### Added
- The buy phase, sidearms, 150 health with regeneration, key rebinding, volume sliders and kill
  banners from pull request #7. It had been merged into another branch after that branch was
  finished, so it had never reached `main`.
- Sights and draw animations for the Peashooter, the Sawn-Off and the Hand Cannon.
- An arc pointing at whoever hit you, red screen edges, and a line saying who knocked you out, with
  what, and how much health they had left.
- Enemies' footsteps, landings and jumps, from where they are. Sprinting is loud, walking is
  quiet, crouching is silent.
- Tab: everyone's kills, deaths and damage.
- F3: a debug overlay.
- A sky with a sun and clouds, sun shadows, and slight weathering on walls and floors. Shadows fall on
  the level only, never on fighters, so nobody can hide in one.
- `docs/CODE_GUIDE.md` and this file.

### Smoother
- The camera glides when you crouch, slide, step onto an edge or grab a rope, instead of jumping.
- Taps are never lost between steps, and the click that closes a menu does not fire your gun.
- Closing a menu can no longer turn your view.

### Fairer
- **Stepping off the side of stairs or a ramp could wedge you against it**, unable to move any way.
  Fixed, with a test.
- The Longshot goes to whoever is closest if two people reach it in the same step. It used to go
  to the west team.
- Spawns moved half a metre, so both teams' bots start their routes from mirrored points. Bots on
  the west side used to start a metre further along. Measured over
  2,000 matches each: west's share of first kills went from 51.5% to 50.4%, and its share of rounds
  from 50.8% to 49.4%. Both are now within chance of even.
- Bots go round open doors, and one standing still to aim no longer counts as stuck. Measured:
  stuck 4.9 times a
  minute before, 0.16 after.

### Interface
- Laid out in units that scale with the window, so it takes the same share of the screen at any size.
- One font, one palette and one kind of panel. Text over the world always has a panel behind it.

- The kill banner is smaller and lower, so it can't cover your next target.
- Crate edges no longer flicker.

### Code
- `src/game/main.cpp` went from 1,521 lines (1,235 before pull request #7) to 72. Its parts are now files with one job each;
  `docs/CODE_GUIDE.md` lists them.
- `tests/tests.cpp` is now one file per topic, with shared helpers in `tests/helpers.hpp`.
- Removed functions and fields that nothing used.

### Changed keys
- Slide is Ctrl only. C used to work too; you can bind it under Settings > Controls.
