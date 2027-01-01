# 3v3 Arena: design notes

Apesex Legends is a three-against-three arena shooter. This page explains the mode, the
movement tuning and how the map plays, with the numbers behind each choice. The rules live
in `src/sim/match.cpp`, the movement in `src/sim/movement.cpp` and the map in
`src/sim/map.cpp`.

## What makes it fun, in three lines

1. **Movement is the skill ceiling.** Anyone can run and shoot. Air strafing, slide hops,
   tap strafes, wall bounces and mantle jumps let a good player arrive at a fight faster,
   from an angle nobody expected.
2. **Fights happen in three dimensions.** The Packhouse has two floors, a roof, holes
   between them and many ways in, so "where is he?" has more than one answer.
3. **Every round ends.** No respawns, and a capture zone that opens late, so a round can't
   be won by hiding in a corner.

## Original work

The brief asked for a map like a well-known combat building from a battle royale: a
building with a rope, many doors and lots of climbing. Bananaworks and its Packhouse are an
original level built to deliver those *gameplay ideas* (vertical fights, a rope to the roof,
several entries, climb routes). The layout, name, look, characters, guns and sounds are not
taken from any other game. Generic mechanics (air strafing, slides, mantles, ropes,
elimination rounds, capture zones) are shared by many shooters and are written here from
scratch.

## Inspirations from other arena shooters

| Idea | Seen in | How it shows up here |
|---|---|---|
| Short elimination rounds, no respawns | Counter-Strike, Valorant, Call of Duty's Gunfight | Rounds of 90 s, first to 4 |
| A late objective that ends stalemates | Gunfight's overtime flag | The zone opens 40 s in; hold it alone for 5 s |
| A control point on high ground | King of the Hill modes, Overwatch control maps | The zone is on the Packhouse's upper floor, under the roof hatches |
| Power positions with a price | Halo's towers and catwalks | The roof sees the whole yard, but has low cover and four ways up |
| Air strafing and bunny hopping | Quake, Half-Life, Counter-Strike: Source | Source air acceleration, exactly as the engines do it |
| Momentum moves | Titanfall, hero shooters | Slide hops, tap strafes, wall bounces, mantle jumps, rope jumps |

## The mode

| Rule | Value | Why |
|---|---|---|
| Teams | 3 against 3 | Small enough that every player matters, big enough to flank |
| Buy phase | 10 s, held in your spawn room, no shooting | Time to buy and pick a route; nobody gets a head start |
| Health | 150, no shield; heals 10 a second after 5 s without a hit | One number to read; a won fight that was close can still be recovered from |
| Round length | 90 s | Long enough to try a flank, short enough that a bad round is soon over |
| Zone opens | 40 s into the round | Bots meet after about 14 s, so most rounds end before it; when they don't, it forces the issue |
| Capture | 5 s alone in the zone; your progress drains at half speed while they hold it alone | A full hold is a commitment you can be punished for |
| Time out | The team with more health left wins | No draws for playing safe |
| Match | First to 4 rounds | 4 to 7 rounds, about 3 to 5 minutes |
| Loadout | One primary and one secondary, bought with credits, plus the banana | Winning pays, so the team that is behind has to choose when to save |
| Doors | Shut at the start of each round | The same building every round |

Kills appear in the feed, the scoreboard shows a pip for each living fighter, and the HUD
counts down to the zone and then shows each team's capture bar.

## Movement tuning

All numbers are in `MoveTuning`. The aim is fast but readable: you can follow an enemy with
your eyes, and a mistake costs speed rather than stopping you dead.

| Number | Value | What it does |
|---|---|---|
| `walkSpeed`, `sprintSpeed` | 4.8, 7.2 m/s | A sprint crosses the yard's open middle in about 3 s |
| `slideBoost`, cooldown | +2.5 m/s, 2 s | A slide is a burst, not a way of life |
| `airWishSpeed` | 0.9 m/s | The small budget that makes Source air control work. From a sprint, one jump of perfect strafing reaches 9.4 m/s; from 9 m/s, 10.8 |
| `airAccelerate` | 12 | How fast that budget fills. Higher feels twitchier |
| `airSoftCap`, scale | 11 m/s, 0.25 | Past 11 m/s strafing gains a quarter as much, so speed stays readable |
| `absoluteMaxSpeed` | 16 m/s | A hard stop for any combination of moves |
| `tapStrafeWindow`, cost | 0.12 s, 4% per tap | Up to about 80 degrees of turn per tap, never a speed gain |
| `wallBounceWindow` | 0.15 s | Long enough to land on purpose, short enough to need it |
| `wallBounceOut`, `wallBounceUp` | 5 m/s, 5.4 m/s | Enough to reach a ledge you couldn't mantle from the ground |
| `mantleJumpForward` | 7.5 m/s | Faster than a sprint, so climbing into a fight doesn't make you a target |
| `ropeClimbSpeed`, `ziplineSpeed` | 6.5, 11 m/s | The Packhouse rope takes 1.25 s from the yard to the roof |

`docs/MOVEMENT_AND_GUNPLAY.md` explains each rule. Every movement tech has a test.

## The map: Bananaworks

![Bananaworks from above](bananaworks.png)

![Plan of the yard and of each floor of the Packhouse](bananaworks_plan.png)

A banana packing plant, 76 by 52 m, fenced in by jungle. It has half-turn symmetry: turn it
round its centre and it is the same, so neither team has the better side. A test checks
that every box has a twin, and the bots' map of it is symmetric too.

### Three lanes

From each spawn there are three ways forward:

1. **The near yard** (north for west, south for east): containers, a tall tank and a ramp
   up onto a container roof. It leads to the Packhouse's north door, the vault window and
   the rope.
2. **The Packhouse itself**, by the side door facing your spawn, or by the tall container
   against its wall: crate, container, then mantle into an upper window.
3. **The far yard and the roof**: the other rope goes straight up to the roof, which looks
   down on both yards.

### The Packhouse

Ground floor: four outside doors, a vault window on each long side, packing tables to fight
round, and a stairwell along each long wall. In the middle, a crate stack sits under a 4 m
hole in the floor above: small crate, big crate, then jump across and mantle up through the
hole onto the upper floor. It's the fastest way into the zone, and the most exposed.

Upper floor: the zone ring around the atrium hole. A small room in two corners, each with a
door and an open doorway, looks out of two windows. Crates under each roof hatch make a
staircase up: step, big crate, roof.

Roof: low parapets and air units for cover, the ropes arriving at two gaps in the parapet,
and the hatches dropping straight into the zone.

So the zone can be reached from the stairs, from the atrium climb, from the upper windows
and from the roof hatches. A team holding it has to watch four directions.

### Doors

Press E to open or close a door in front of you. It swings away from you, or towards you if
someone stands on the far side, and it won't swing or shut into anybody. Doors block shots
and sight, so a shut door is cover and a sound you can't hear yet. Shots break a door after
160 damage (nine Carbine hits); a broken door is gone until the next round.

### Movement routes worth learning

- From the rope, jump towards the upper window beside it.
- Bounce off the tank or a container to reach a container roof the bots can't.
- Slide down the stairs and hop out of the slide through the door at the bottom.
- Mantle jump out of the atrium hole to clear the zone ring in one move.

### How bots play it

`match_sim` plays whole matches between bots with no window. 100 matches with seeds
1000 to 1099:

| Measure | Result |
|---|---|
| Rounds won | west 296, east 291 (50% to 50%) |
| Matches won | west 53, east 47 |
| Round length | 13.4 s of live play on average |
| How rounds ended | 582 elimination, 5 zone, 9 draws (the last two fighters trading blasts) |
| Where people died | Packhouse ground floor 49%, roof 30%, upper floor 17%, yard 4% |
| Kills by gun | SMG 28%, Hand Cannon 20%, Sawn-Off 18%, Carbine 16%, Scattergun 9%, Peashooter 4%, Longshot 3%, banana 1% |
| Longshot | taken in 522 of 596 rounds |
| Moves used | 1310 rope rides, 2310 doors opened, 265 slide hops, 58 wall bounces, 58 rope jumps |
| Bots stuck | 4.3 replans per minute of play across all six bots, each one a short pause |

Bots use doors, stairs, the atrium climb, the ropes and the hatches, but they don't
wall bounce or tap strafe on purpose (the counts above come from them changing direction in
the air), so a skilled person has routes the bots don't. Most bot fights happen on the
Packhouse ground floor because bots all head for it early. People spread out more.

## The guns

Each gun owns a range band, so where you choose to fight decides what you hold.

| Gun | Band | Numbers | Feel |
|---|---|---|---|
| Carbine | 16 m and out: the yard, roof to roof | 20 damage, 640 RPM, 28 rounds, 2900 | A learnable spray, "the hook". 8 body shots kill |
| SMG | 7 to 16 m: the floors and the stairs | 13 damage, 1000 RPM, 27 rounds | Shreds, but falls off fast |
| Scattergun | Under 7 m: doorways, the hatch, the atrium | 9 pellets of 12, 72 RPM, 5 shells | 108 point blank, so two blasts or a blast and a burst |
| Longshot | Anywhere you can see, once you hold it | 95 damage (180 to the head), 48 RPM, 4 rounds, no reload | The power weapon: one per round, on the roof |
| Peashooter | Secondary, free | 26 damage (52 to the head), 400 RPM semi-automatic, 12 rounds | Three headshots kill. The gun you start every match with |
| Sawn-Off | Secondary, under 5 m | 12 pellets of 10, two shells, 2.2 s reload, 300 | A cheap ambush: two blasts and then you're exposed |
| Hand Cannon | Secondary, any range standing still | 55 damage (151 to the head), 140 RPM semi-automatic, 6 rounds, 800 | One headshot kills, but every m/s you move adds 0.55 degrees of spread, aimed or not |
| Banana | Melee, 2.1 m | 60 damage, a swing every 0.6 s; three hits finish a fresh fighter | Always carried, never runs out |

The Scattergun's pellets leave in the same ring every time (a centre pellet, an inner ring
and an outer ring), so close range is about aim, not luck. One blast never kills from full
health, which keeps a doorway ambush beatable: the person who walked in can still
answer. It settles between pumps, so the view is back on target for the next blast. Q swaps
to the last weapon you held, so "Scattergun out for the door, Carbine back for the roof" is
one key, if those are the two you brought.

### Sights

Aiming brings each gun's own sight to the eye, and the sight is the crosshair: shots go
exactly where it points, recoil included. `src/game/viewmodel.cpp` holds the numbers.

| Gun | Sight | Zoom |
|---|---|---|
| Carbine | Red dot in a wide, thin window | 1.4x |
| SMG | Open irons: a thin rear ring, and a post between two short wings | 1.25x |
| Scattergun | Ghost ring at the back, a bead at the muzzle | 1.15x |
| Longshot | A scope. It can't be aimed any other way | 3x |

Zoom is a ratio of tangents, so 3x makes things look three times bigger at any field of view.
Mouse speed is divided by the zoom, so the world moves past every sight equally fast.

### The banana

Everyone's melee weapon: 60 damage, 2.1 m, one swing every 0.6 s. Three hits finish a fresh
opponent in 1.3 s, slower than any gun, so it is for finishing someone or for an empty
magazine. It hangs on a finger ring in its stem, so drawing it is two full turns round the
finger, a catch, and a flick of the wrist.

### Drawing a weapon

Changing weapons takes 0.4 s for every weapon, as it did before the animations. Each has its
own move: the Carbine comes up muzzle first and gets a tap on its bolt, the SMG is flicked
level from its side, the Scattergun is heaved up and racked, the Longshot swings across from
the shoulder. Flourishes that last longer are cut short if you shoot or aim, so an animation
never costs you a fight.

### The Longshot

Arena shooters give a round a second objective by putting one strong gun somewhere risky.
The Longshot appears in the middle of the Packhouse roof four seconds into each round, under
a gold ring and a beam you can see from the yard, and the HUD counts it down. Walk over it to
take it. Two body shots or one headshot kills; hip fire is wild; the scope zooms in and slows
the mouse; four rounds and it is thrown away. Both spawns are the same climb from it, so the
first decision of every round is who goes up for it and who covers them.

Bots send one player a team for it and take it in most rounds, but they rarely land its
slow, precise shots (3% of kills), so in practice it is a weapon for people. If it starts to
decide too many rounds against people, the dials are `longshotAt` in `MatchConfig` and its
damage in `weapons()`.

## The bots

`ArenaBot` (`src/sim/arena_bot.cpp`) aims like the duel bot, and finds its way with
`NavGraph` (`src/sim/nav.cpp`): a point every metre on everything you can stand on, linked
by walking, drops, mantles, jumps across gaps and the ropes, built from the level itself.
Each slot has a lane, and teammates share where they last saw each enemy. What to do next
(hunt, fight, retreat, regroup, take the zone) is decided in `tactics.cpp`; see
[BOT_TACTICS.md](BOT_TACTICS.md). Each bot adds a little noise to its route costs every round, so a
team doesn't always take the same door.

## Tools

    build/bin/match_sim 100              play 100 bot matches and print the numbers above
    build/bin/match_sim --map > map.csv  the map as rows, for:
    python tools/map_plan.py map.csv docs/bananaworks_plan.png
    build/bin/apesex_legends --overview docs/bananaworks.png

## What to try next

- Teach the bots to lead and wait with the Longshot, so it is a threat in their hands too.
- Route timing from each spawn to each entrance, from `match_sim`, as a table.
- Teach the bots to wall bounce onto the container roofs, so the tech routes are contested.
- Footsteps that sound different on metal, wood and concrete.
