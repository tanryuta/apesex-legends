# Apesex Legends

A small first-person shooter prototype in C++20, starring monkeys in glasses. Movement flows
the way it does in a fast hero shooter (slides, slide-hops, mantling, sliding down slopes),
every gun has a fixed spray pattern you can learn, and a balance simulator runs thousands of
bot duels without a window.

![Gameplay, with the spray pattern overlay on](docs/gameplay.png)

![The three characters](docs/characters.png)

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

On Linux the commands are the same, after installing the packages listed in
`.github/workflows/ci.yml`. That workflow also builds and tests every push on GitHub.

## Controls

| Input | Action |
|---|---|
| WASD, mouse | Move, look |
| Shift | Sprint |
| Ctrl or C while sprinting | Slide (faster downhill, slower uphill) |
| Space | Jump. Jump out of a slide to keep its speed; hold Ctrl as you land to slide again |
| Space at a ledge, holding W | Mantle onto it (ledges 0.5 to 1.7 m above your feet) |
| Left / right mouse | Fire / aim |
| R, 1, 2 | Reload, Carbine, SMG |
| P | Show the spray pattern around the crosshair |

`apesex_legends --demo` lets a bot play, which is handy for recording.
`apesex_legends --showcase characters.png` saves a close-up of the three monkeys.

How the movement and the spray patterns work, and why each number is what it is, is in
[docs/MOVEMENT_AND_GUNPLAY.md](docs/MOVEMENT_AND_GUNPLAY.md).

## Other programs

    build\bin\tests                          run the tests
    build\bin\balance_sim 2000 results       2000 duels at each of 5 distances
    pip install pandas matplotlib
    python tools\analyze.py results          make the charts

## How it fits together

    src/sim/        The rules: movement, weapons, health, bots. No graphics code.
    src/game/       Reads input, draws the world.
    src/headless/   Runs the same rules with no window, as fast as possible.
    tests/          Runs the same rules one piece at a time.

- **Fixed timestep.** The simulation always advances 1/60 s, so physics does not depend on
  frame rate. Drawing blends between steps to stay smooth.
- **Commands.** People and bots both produce a `Command` each step, so both obey the same rules.
- **Repeatable.** The same seed gives the same fight, so a balance change can be compared on
  identical fights.

## What I built

<!-- Fill this in as you go, and keep it accurate. For example:
The project started from an AI-assisted scaffold (movement, collision, weapons, basic bots).
The movement upgrade (mantling, ramps, jump buffering), the fixed spray patterns and the
monkey characters were also AI-assisted.
I designed and wrote: shield recharge, damage falloff, cover search, ... -->

## Credits

[raylib](https://github.com/raysan5/raylib) (zlib licence) and
[doctest](https://github.com/doctest/doctest) (MIT licence).
