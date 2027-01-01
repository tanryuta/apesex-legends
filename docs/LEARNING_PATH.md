# Learning path

The code you have is a working but unfinished game. One function is a stub for you to
write, with a test waiting. After that come larger features with no tests, which are
the ones worth talking about in an interview.

Commit to Git after every step with your own message. A history that grows over time shows
how you work.

## Step 0: Play it and break it

1. Build and run (see the README). Sprint, hold CTRL to slide, and jump out of the slide.
   Slide down a ramp, jump at a crate while holding W to mantle, and press P to see the
   spray pattern. `docs/MOVEMENT_AND_GUNPLAY.md` explains how each of these works.
2. In `src/sim/movement.hpp`, change `slideBoost`, `gravity` and `airWishSpeed` one at a time.
   Rebuild and feel the difference. Then run `tests` and see which ones notice.
3. Read the code in this order: `world.hpp`, `World::step` in `world.cpp`, `movement.cpp`,
   then the loop in `src/game/play.cpp`. For the arena: `map.cpp`, `match.cpp`, then
   `nav.cpp` and `arena_bot.cpp`. `docs/ARENA_DESIGN.md` explains why each rule exists.
4. Change one stroke of the Carbine's pattern in `weapon.cpp`, press P in game, and run the
   tests. Which test notices, and why does it still pass the "same every time" test?

You are ready to move on when you can answer these without looking:

- Why does the simulation take fixed steps instead of using the frame time directly?
- Why do people and bots both produce a `Command`?
- Why does `World::advance` test a whole segment instead of a point?
- Why must `src/sim` never include raylib?
- Why is a jump a press with a buffer, rather than "jump while space is held"?
- Why does recoil only recover after you stop firing?

## Step 1: Health regeneration (`src/sim/health.cpp`)

This one is now written: there are no shields any more, and health comes back slowly after
five seconds without a hit. Read `updateHealthRegen` and its test ("health: comes back
slowly"). It is the smallest gameplay feature in the game, and shows how `dt` turns a
per-second rate into a per-step change. Then change `kRegenRate` and `kRegenDelay`, run
`match_sim`, and see whether rounds or retreats change. Which number matters more, and why?

## Step 2: Damage falloff (`src/sim/weapon.cpp`)

This one is now written too. Read `falloffMultiplier` and its tests ("weapon: damage falls off").
Why is there no division by zero when start and end are equal? Then play a few rounds, change one
distance in `weapons()`, and run `balance_sim 2000` and `tools/analyze.py` before and after. Which
distances changed, and which stayed exactly the same? [TUNING.md](TUNING.md) has every number.

## Step 3: Bots find cover (`src/sim/bot.cpp`)

A small search problem: generate candidate spots, reject bad ones, keep the nearest. When it
works, the bots change behaviour without any other edit: they run when badly hurt, wait
there to heal, and come back.

Then improve on it using what you know from ranked play. When is running away the wrong
choice? Should a bot retreat if its enemy is just as hurt?

## Step 4: Balance the weapons

In `match_sim`, the SMG and the Sawn-Off win about twice the fights they lose, and the Carbine half
of its own. Is that a problem, or what close-range guns are for on a map like this? Decide on a target
first (for example, "no more than 75% at its best range"), then change **one** number, rerun,
and write a one-page `docs/BALANCE.md`: the question, both charts, your change, and what the
simulator cannot tell you.

Be honest about the limits. The bots never move closer or further away, only strafe, and
all have the same aim.

## Step 5: Pathfinding

The arena bots already find their way with `NavGraph` (`src/sim/nav.cpp`): points on every
walkable surface, linked by walking, drops, mantles and ropes, searched with A*. The duel and
practice bots (`bot.cpp`) still walk straight at you and get stuck. Two good exercises:

- Give the practice bots a `NavGraph` of the practice arena. You'll need to build it from a
  list of boxes instead of an `ArenaMap`. What breaks, and why?
- Teach `NavGraph` a new kind of link, a wall bounce: from the ground next to a tall wall up
  onto a ledge that only a bounce reaches (the containers in the south-west and north-east
  of Bananaworks). Then teach `ArenaBot` to do it. Draw the routes on screen while you debug.

## Step 6: An ability you design

This is the piece to show recruiters, so make it your own and not a copy of an Apex
ability. Some starting points:

- a shield that slides along the ground ahead of you
- a marker you throw, then swap places with
- a pulse that shows where enemies *were* two seconds ago

Write half a page of design first: what it does, its cooldown, how an enemy beats it, and
what happens in the awkward cases (thrown at a wall, used while dying, two at once). Add the
button to `Command`, put the rules in `src/sim`, write your own tests, and only then draw it.

## Step 7: Tuning panel

Add Dear ImGui (with rlImGui) and expose `MoveTuning` as sliders, so you can change the feel
while playing. Game studios hire people just to build tools like this.

## Step 8: Measure performance

Raise the bot count until the simulation takes longer than one step (16.7 ms). Use the profiler
in Visual Studio (Debug > Performance Profiler). Fix the largest cost and record
the before and after numbers. Likely suspects: every shot is tested against every box, and
every bot checks line of sight on every step.

## Step 9: Ship it

- Put a Windows build on a GitHub release.
- Record a 60-second video. Open with your ability, not a title card.
- Rewrite the README around what *you* built.

## Good questions to be ready for

- What would change if this were an online game? (Who decides whether a shot hit?)
- What was the hardest bug, and how did you find it?
- What would you do differently if you started again?
