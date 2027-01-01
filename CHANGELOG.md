# Changelog

Newest first. "Measured" numbers come from `match_sim`, which plays bots against bots.

## Unreleased: arena shooter clean-up

### Removed
- **The capture zone**, everywhere: rules, bots, interface, map plan, simulator options and tests.
  A round now ends when a team is out, or after 90 s, when the team with more health left wins.
- The older bots, the `--versus`, `--old` and `--zone` options that compared them, and the CI step
  that ran them.
- The Loadout menu. The buy phase decides your guns now.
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
- Tab: everyone's kills, deaths, damage and credits.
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
