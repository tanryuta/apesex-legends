# Tuning: the numbers to change after a playtest

Change a number, rebuild, play. Nothing else needs editing.

## Run speed

`src/sim/weapon.cpp`, the `runSpeed` line of each weapon in `weapons()`. It multiplies walking,
sprinting, crouching and aiming speed on the ground. 1.00 is the speed in `MoveTuning`
(`sprintSpeed` 6.60 m/s, `walkSpeed` 4.41 m/s, in `src/sim/movement.hpp`), which moves everyone at
once. Those two are Apex Legends' speeds with a gun out, and the banana's 1.15 is Apex's holstered
speed: see "Apex Legends numbers" below.

| Weapon | `runSpeed` | Sprint |
|---|---|---|
| Banana | 1.15 | 7.6 m/s |
| Peashooter | 1.06 | 7.0 m/s |
| Sawn-Off | 1.04 | 6.9 m/s |
| Hand Cannon | 1.02 | 6.7 m/s |
| SMG | 1.00 | 6.6 m/s |
| Scattergun | 0.96 | 6.3 m/s |
| Carbine | 0.95 | 6.3 m/s |
| Longshot | 0.85 | 5.6 m/s |

- Crossing the arena takes about 10.0 s with the banana out, 12.1 s with the Carbine and 13.5 s with
  the Longshot.
- Switching takes 0.4 s (`kSwapSeconds` in `src/sim/world.cpp`), and until it ends you move at the
  slower of the two speeds. So you can't gain by flicking to the banana and back.
- Speed in the air is not changed, and neither are ropes or climbing.
- In Apex, every weapon moves at the same speed when not aimed. Here they don't, on purpose (the
  loadout menu's Mobility bar): setting every `runSpeed` to 1.00 would match Apex. That is a weapon
  number, so it is left for you to decide.

## Apex Legends numbers

Movement uses Apex's published velocities, converted at one inch a unit (Apex counts in
inches, like the Source engine it grew from). Source: the community's
[velocity list on the Apex Movement Wiki](https://apexmovement.tech/wiki/articles/Wiki%20help%3EVelocities%20collected%20in%20one%20place),
read on 1 January 2027, with the 15% holstered bonus also given by
[Dexerto](https://dexerto.com/apex-legends/apex-legends-how-do-different-legends-abilities-weapons-affect-movement-speed-353298).
"est." marks a number with no published figure.

| What | `MoveTuning` | Apex | Here |
|---|---|---|---|
| Walk, gun out | `walkSpeed` | 173.5 u/s | 4.41 m/s |
| Sprint, gun out | `sprintSpeed` | 260 u/s | 6.60 m/s |
| Crouch walk, gun out | `crouchSpeed` | 80 u/s | 2.03 m/s |
| Holstered | banana `runSpeed` 1.15 | 199.5 / 299 / 92 u/s | 5.07 / 7.59 / 2.34 m/s |
| Jump, upwards | `jumpSpeed` | 285 u/s | 7.24 m/s |
| Gravity | `gravity` | est. 750 u/s² | 19.05 m/s² |
| Slide boost | `slideBoost` | 150 u/s | 3.81 m/s |
| Fastest a boost takes you | `slideMaxSpeed` | 400 u/s | 10.16 m/s |
| Climbing a ledge | `mantleClimbSpeed` | 225 u/s | 5.72 m/s |
| Wall bounce, whole speed | `wallBounceMinSpeed`, `wallBounceMaxSpeed` | 350 to 484 u/s | 8.89 to 12.29 m/s |
| Superglide | `superglideSpeed` | about 540 u/s | 13.72 m/s |
| Superglide, upwards | `superglideUp` | est. | 3.0 m/s |
| Aiming slows you to | `adsSpeedScale` | est. | 0.6 |

The Apex Legends wiki on Fandom gives 10.3 m/s for a superglide, lower than the 540 u/s above;
the table uses the movement wiki's figure. Jumps go higher than before (1.38 m against 1.05 m)
but last as long, because gravity is stronger too. Combined with a mantle (ledges up to 1.7 m
above your feet), you can now climb onto something about 3.1 m high. The tall container by each
Packhouse is 3.1 m, so it still needs its step crate.

## Shooting feel

| What | Where | Value |
|---|---|---|
| Time to raise each sight | `adsSeconds` in `weapons()`, `src/sim/weapon.cpp` | est.: Carbine 0.24 s, SMG 0.18, Scattergun 0.20, Longshot 0.38, Peashooter and Sawn-Off 0.16, Hand Cannon 0.20 |
| Flinch from being hit | `FlinchRules` in `src/sim/world.hpp` | est.: 0.02 degrees up per point of damage, at most 1.5 from one hit |

While the sight comes up, the hip-fire cone shrinks to nothing, so a shot fired half way up is
half way accurate, as in Apex. Lowering takes two thirds as long. Recoil patterns, recovery,
bullet speed and drop are unchanged: they were already projectile-based with fixed patterns,
which is how Apex's guns work.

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

## Game modes

[GAME_MODES.md](GAME_MODES.md) has the rules. The numbers:

| What | Where |
|---|---|
| Team deathmatch: knockouts to win (50), time limit (600 s), respawn time (4 s), spawn guard (2 s), Longshot return (30 s) | `DeathmatchRules` in `src/sim/match.hpp` |
| Search and destroy: plant (4 s), defuse (7 s), fuse (40 s), when sides swap (4 rounds), reaches | `DemolitionRules` in `src/sim/match.hpp` |
| Rounds to win, round length, when the Longshot first appears, per mode | `configFor()` in `src/sim/match.cpp` |
| Where the sites are | `m.sites` in `makeBananaworks()`, `src/sim/map.cpp` |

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
    build/bin/match_sim 20 --mode snd     the same for search and destroy (or --mode tdm)

Bots are only a hint. They fight close, and never pick a weapon for its speed.
