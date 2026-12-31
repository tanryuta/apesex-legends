# Apesex Legends

A three-against-three arena shooter in C++20, starring monkeys in glasses. Movement is
Source-engine air strafing plus momentum tech from fast hero shooters (slide hops, tap
strafes, wall bounces, mantle jumps, rope jumps), the map is built around a two-storey
building with doors, ropes and climbing routes, every gun has a fixed spray pattern you can
learn, and two simulators play thousands of bot duels and whole bot matches without a
window.

![Two monkeys from the orange team by the Packhouse rope](docs/gameplay.png)

![The three characters](docs/characters.png)

![First person, with the banana-magazine Carbine](docs/first_person.png)

## The game

**3v3 Arena on Bananaworks.** You and two bot teammates against three bots. Rounds are
elimination with no respawns; 40 seconds in, a capture zone opens on the upper floor of the
Packhouse, and holding it alone for 5 seconds wins the round. First to four rounds wins.
Everyone has 150 health and no shield, and heals slowly after 5 seconds without a hit.
Each round opens with 10 seconds of buy time, held in your spawn room: spend credits on a
primary (Carbine, SMG or Scattergun) and a secondary (the free Peashooter, the Sawn-Off or
the Hand Cannon). The Coconut Club is always with you. Four seconds into each round a
Longshot power weapon appears on the Packhouse roof for whoever gets there first.
[docs/ARENA_DESIGN.md](docs/ARENA_DESIGN.md) explains the mode, the movement tuning and how
the map plays, with a plan of every floor.

![Bananaworks from above](docs/bananaworks.png)

Bananaworks and its Packhouse are an original level. It was designed to deliver the
gameplay of a famous battle royale combat building (vertical fights, a rope to the roof,
many doors, lots of climbing) without copying its layout, look, names, characters, weapons
or sounds. See "Original work" in the design notes.

## Build it on Windows

1. Install [Visual Studio Community](https://visualstudio.microsoft.com/) with the
   **Desktop development with C++** workload. It includes the compiler and CMake.
2. Open **Developer PowerShell for VS** from the Start menu and go to this folder:

       cd path\to\apesex-legends
       cmake -B build
       cmake --build build --config Release

   The first build downloads [raylib](https://www.raylib.com/), so it needs the internet.
3. Play:

       .\build\bin\apesex_legends.exe

To play without building: open the latest run under **Actions** on GitHub and download
`apesex-legends-windows` (you need to be signed in to GitHub).

On Linux the commands are the same, after installing the packages listed in
`.github/workflows/ci.yml`. That workflow also builds and tests every push on GitHub.

## Controls

| Input | Action |
|---|---|
| WASD, mouse | Move, look |
| Shift | Sprint |
| Ctrl or C while sprinting | Slide (faster downhill, slower uphill) |
| Space, or mouse wheel down | Jump. Jump on the step you land to keep your speed (bunny hop) |
| Space at a ledge, holding W | Mantle onto it (ledges 0.5 to 1.7 m above your feet) |
| E | Open or close the door in front of you, or grab a rope |
| Left / right mouse | Fire / aim (the Peashooter, Sawn-Off and Hand Cannon fire once per click) |
| R, 1, 2, 3, Q | Reload, primary, secondary, Coconut Club, back to the last weapon |
| 4 | The Longshot, once you've taken it from the roof |
| B | Open or close the buy menu (it opens by itself at the start of each buy phase) |
| P | Show the spray pattern around the crosshair |
| H | Show or hide the key hints |
| [ and ] | Mouse sensitivity down and up |
| Esc | Pause: settings, controls, or back to the main menu |

Every key except the mouse buttons can be changed under Settings > Controls. Mouse speed,
field of view, three volume sliders (everything, guns and steps, hits and kills), bot
difficulty and fullscreen are in Settings too. They are kept in `settings.cfg` next to the
game.

### The HUD and the buy phase

Health is in the bottom left; what a hit just took shows in red for a moment, and a green
pulse shows while you heal. The weapons you carry are in the bottom right, the one in hand
lit up with its ammo above. Each kill puts up a banner, a monkey with a banana round it for
every kill you have in the round, and plays a chime that climbs with each one.

![The buy menu](docs/buy_menu.png)

![The HUD with a Carbine and a Hand Cannon](docs/hud.png)

![The kill banner after two kills in a round](docs/kill_banner.png)

| Credits | |
|---|---|
| Start of the match | 800 |
| Win a round | 3000 |
| Lose a round | 1900, plus 500 for each loss in a row before it, up to 2900 |
| Each kill | 200 |
| Most you can hold | 9000 |

Survive a round and you keep what you bought; die and you are back to the Peashooter.
Click something you bought in this buy phase to sell it back, and buying a different gun
for the same slot refunds the first. Prices: SMG 1600, Scattergun 1850, Carbine 2900,
Sawn-Off 300, Hand Cannon 800. Bots buy their favourite primary when they can afford it
and a secondary with what is left.

### Movement tech

| Move | How |
|---|---|
| Air strafe | In the air, hold A or D and turn the mouse the same way. Speed builds |
| Slide hop | Sprint, slide, jump, and land holding Ctrl to slide again |
| Tap strafe | In the air at speed, tap W (or scroll the wheel up) while turning: your momentum swings to where you look |
| Wall bounce | Jump just after you hit a wall in the air, or let go of W and jump as a mantle starts |
| Mantle jump | Hold W and jump near the top of a climb to launch over the ledge |
| Rope jump | Jump off a rope: you keep some of its speed and fly where you look |

The game flashes the move's name when you pull one off. How each one works, and why each
number is what it is, is in [docs/MOVEMENT_AND_GUNPLAY.md](docs/MOVEMENT_AND_GUNPLAY.md).

### Other ways to run it

    apesex_legends --play                  skip the menu and start a match
    apesex_legends --freeroam              Bananaworks with nobody fighting back: learn the routes and tech
    apesex_legends --practice              the old open arena, free for all with respawns
    apesex_legends --demo                  bots play every slot; you watch through fighter 0
    apesex_legends --watch 3               the same, through fighter 3
    apesex_legends --chase 3               the same, from behind fighter 3
    apesex_legends --seed 12               a different match
    apesex_legends --bots hard             easy, normal or hard bots
    apesex_legends --showcase F.png        a close-up of the characters
    apesex_legends --guns F.png            a close-up of the guns
    apesex_legends --gun 2                 start holding the Scattergun
    apesex_legends --credits 4000 --buy 0  start with 4000 credits and buy the Carbine
    apesex_legends --overview F.png        the whole map from above
    apesex_legends --demo --shot F.png 600 a picture after 600 frames
    apesex_legends --sounds folder         write every sound effect out as a WAV file

![Every weapon: primaries and the Longshot on the left, sidearms and the club on the right](docs/guns.png)

## Other programs

    build\bin\tests                          run the tests
    build\bin\match_sim 100                  100 bot matches on Bananaworks: balance, round
                                             endings, where kills happen, stuck bots
    build\bin\match_sim --versus 100         the tactical bots against the older, simpler ones
    build\bin\balance_sim 2000 results       2000 duels at each of 5 distances
    pip install pandas matplotlib
    python tools\analyze.py results          make the duel charts
    pip install pillow
    build\bin\match_sim --map > map.csv
    python tools\map_plan.py map.csv plan.png   a plan of the map

## How it fits together

    src/sim/        The rules: movement, weapons, health, doors, the map, the bots'
                    navigation, the 3v3 match. No graphics code.
    src/game/       Reads input, draws the world: gfx (lit shapes), models (monkeys and
                    guns), level (the map), main (the loop and the HUD).
    src/headless/   Runs the same rules with no window, as fast as possible.
    tests/          Runs the same rules one piece at a time.

- **Fixed timestep.** The simulation always advances 1/60 s, so physics does not depend on
  frame rate. Drawing blends between steps to stay smooth.
- **Commands.** People and bots both produce a `Command` each step, so both obey the same rules.
- **Bots that score plans.** Six plans, each scored from what a player could know; the best
  one wins. [docs/BOT_TACTICS.md](docs/BOT_TACTICS.md) explains every choice, with numbers.
- **Repeatable.** The same seed gives the same fight, so a balance change can be compared on
  identical fights.
- **Models from shapes.** Every model is built from four lit unit meshes (cube, sphere,
  cylinder, torus), so there are no model files to load and the hit boxes stay where the
  rules put them. The level never moves, so it is baked into one mesh per colour.
- **Sounds from code.** Every sound effect is synthesised when the game starts.

## What I built

<!-- Fill this in as you go, and keep it accurate. For example:
The project started from an AI-assisted scaffold (movement, collision, weapons, basic bots).
The movement upgrade (mantling, ramps, jump buffering), the fixed spray patterns and the
monkey characters were also AI-assisted. The 3v3 arena mode, the Bananaworks map, the bots'
navigation, the Source-style air movement and movement tech, doors and ropes, the lit
models, the bot tactics and the menu were AI-assisted too.
I designed and wrote: damage falloff, cover search, ... -->

## Credits

[raylib](https://github.com/raysan5/raylib) (zlib licence) and
[doctest](https://github.com/doctest/doctest) (MIT licence).
