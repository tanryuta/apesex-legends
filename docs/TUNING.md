# Tuning: the numbers to change after a playtest

Change a number, rebuild, play. Nothing else needs editing.

## Run speed

`src/sim/weapon.cpp`, the `runSpeed` line of each weapon in `weapons()`. It multiplies walking,
sprinting, crouching and aiming speed on the ground. 1.00 is the speed in `MoveTuning`
(`sprintSpeed` 7.2 m/s, `walkSpeed` 4.8 m/s, in `src/sim/movement.hpp`), which moves everyone at once.

| Weapon | `runSpeed` | Sprint |
|---|---|---|
| Banana | 1.15 | 8.3 m/s |
| Peashooter | 1.06 | 7.6 m/s |
| Sawn-Off | 1.04 | 7.5 m/s |
| Hand Cannon | 1.02 | 7.3 m/s |
| SMG | 1.00 | 7.2 m/s |
| Scattergun | 0.96 | 6.9 m/s |
| Carbine | 0.95 | 6.8 m/s |
| Longshot | 0.85 | 6.1 m/s |

- Crossing the arena takes 9.2 s with the banana out, 11.1 s with the Carbine and 12.4 s with the
  Longshot.
- Switching takes 0.4 s (`kSwapSeconds` in `src/sim/world.cpp`), and until it ends you move at the
  slower of the two speeds. So you can't gain by flicking to the banana and back.
- Speed in the air is not changed, and neither are ropes or climbing.

## Damage by distance

`src/sim/weapon.cpp`, the `falloff(gun, start, end, minimum)` line of each weapon. Full damage up to
`start`, `minimum` of it from `end` on, and a straight line between. `start` and `end` are shares of
the arena's length: 0.30 means 30% of the way across.

| Weapon | In the code | Full damage to | Lowest from | Lowest |
|---|---|---|---|---|
| Carbine | `0.30f, 0.70f, 0.80f` | 23 m | 53 m | 80% |
| Hand Cannon | `0.20f, 0.50f, 0.70f` | 15 m | 38 m | 70% |
| Peashooter | `0.16f, 0.40f, 0.65f` | 12 m | 30 m | 65% |
| SMG | `0.10f, 0.33f, 0.55f` | 8 m | 25 m | 55% |
| Scattergun | `0.07f, 0.18f, 0.40f` | 5 m | 14 m | 40% |
| Sawn-Off | `0.04f, 0.12f, 0.30f` | 3 m | 9 m | 30% |
| Longshot | none | any distance | | 100% |

The arena is 76 m long and 52 m wide, and the Packhouse in the middle is 20 by 14 m. The length is
`kArenaLength` in `src/sim/weapon.hpp`. If you resize the map, change it too: every distance above
moves with it, and a test fails until the two agree.

Doors lose damage with distance the same way. Shots from close by still do all of it, so to make
doors tougher up close, raise their health (see the last table).

**Why these distances.** In bot matches half of all hits land within 8 m and 90% within 13 m,
because most fights are in the Packhouse. The old numbers started the Carbine's falloff at 40 m,
where almost nobody is ever hit. People use the yard more than bots do, so expect longer fights
than these, and move the numbers out if guns feel weak there.

One threshold to know: a Hand Cannon headshot does 151 against 150 health, so it only kills in one
hit up to 15 m. Raise its `start` if that feels wrong.

## Bringing teammates back

`ReviveRules` in `src/sim/world.hpp`.

| Number | Now | What it does |
|---|---|---|
| `pickupSeconds` | 0.5 s | Holding E beside the banana. Letting go starts it again |
| `reach` | 1.7 m | How close you have to be |
| `holdSeconds` | 3 s | Standing in your spawn room with it. Stepping out starts it again |

The carrier runs at banana speed, 1.15x, because the banana is what is in their hands. If revives come
too easily, lengthen `holdSeconds` first; it is the part the other team can interrupt.

How long your view stays on your own banana before moving to a teammate is `kOwnBananaSeconds` (2.2 s)
in `src/game/play.cpp`.

## Everything else

| What | Where |
|---|---|
| Damage, fire rate, magazine, reload, spray, spread | `weapons()` in `src/sim/weapon.cpp` |
| Banana damage, reach, swing time, and damage to doors (`doorDamage`) | `MeleeDef` in `src/sim/weapon.hpp` |
| How much a door takes before it breaks | `maxHealth` and `health` (160) in `struct Door`, `src/sim/world.hpp` |
| Time to pick weapons, round length, rounds to win, when the Longshot appears | `MatchConfig` in `src/sim/match.hpp` |
| Bots' aim and reactions | `setDifficulty` in `src/game/options.cpp`, and `MatchConfig` |
| Jump, slide, air strafing, ropes | `MoveTuning` in `src/sim/movement.hpp` |
| Health, and how it comes back | `src/sim/health.hpp` |

## Checking a change

    cmake --build build
    build/bin/tests
    build/bin/match_sim 100       kills by gun, kills per death, distance of hits, who wins

Bots are only a hint. They fight close, and never pick a weapon for its speed.
