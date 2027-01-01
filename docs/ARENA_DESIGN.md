# 3v3 Arena: design notes

APEx ARENA is a three-against-three arena shooter. This page explains the mode, the
movement tuning and how the map plays, with the numbers behind each choice. The rules live
in `src/sim/match.cpp`, the movement in `src/sim/movement.cpp` and the map in
`src/sim/map.cpp`.

## What makes it fun, in three lines

1. **Movement is the skill ceiling.** Anyone can run and shoot. Air strafing, slide hops,
   tap strafes, wall bounces and mantle jumps let a good player arrive at a fight faster,
   from an angle nobody expected.
2. **Fights happen in three dimensions.** The Packhouse has two floors, a roof, holes
   between them and many ways in, so "where is he?" has more than one answer.
3. **It is only about the other team.** Nothing to capture: knock them out,
   and stop them carrying each other home.
   Out of time, the team with more health left wins, so hiding while behind loses.

## Original work

The brief asked for a map like a well-known combat building from a battle royale: a
building with a rope, many doors and lots of climbing. Bananaworks and its Packhouse are an
original level built to deliver those *gameplay ideas* (vertical fights, a rope to the roof,
several entries, climb routes). The layout, name, look, characters, guns and sounds are not
taken from any other game. Generic mechanics (air strafing, slides, mantles, ropes,
elimination rounds, loadouts) are shared by many shooters and are written here from
scratch.

## Inspirations from other arena shooters

| Idea | Seen in | How it shows up here |
|---|---|---|
| Short elimination rounds | Counter-Strike, Valorant, Call of Duty's Gunfight | Rounds of 90 s, first to 4 |
| Choosing guns between rounds | Counter-Strike, Gunfight | 10 s to pick one primary and one secondary, free |
| Lighter weapons run faster | Counter-Strike | Banana 1.15x, Carbine 0.95x, Longshot 0.85x |
| Power positions with a price | Halo's towers and catwalks | The roof sees the whole yard, but has low cover and four ways up |
| Air strafing and bunny hopping | Quake, Half-Life, Counter-Strike: Source | Source air acceleration, exactly as the engines do it |
| Momentum moves | Titanfall, hero shooters | Slide hops, tap strafes, wall bounces, mantle jumps, rope jumps |

## The mode

| Rule | Value | Why |
|---|---|---|
| Teams | 3 against 3 | Small enough that every player matters, big enough to flank |
| Loadout phase | 10 s, held in your spawn room, no shooting | Time to pick weapons and a route; nobody gets a head start |
| Health | 150, no shield; heals 10 a second after 5 s without a hit | One number to read; a won fight that was close can still be recovered from |
| Round length | 90 s | Long enough to try a flank, short enough that a bad round is soon over |
| Time out | The team with more health left wins; equal health is a draw | Hiding only pays if you are ahead, so the other team has to come to you |
| Coming back | Hold E 0.5 s with your banana out to pick a teammate up, then 3 s in your own spawn | A second chance that costs something: the carrier is unarmed, and the spawn is far from the fight |
| Match | First to 4 rounds | 4 to 7 rounds, about 3 to 5 minutes |
| Weapons | One primary, one secondary and the banana, all free | Every round starts even, so the choice is about how you want to fight, not what you can afford |
| Doors | Shut at the start of each round | The same building every round |

Kills appear in the feed, the score shows a dot for each living fighter, and holding Tab shows
everyone's numbers.

The first version had a zone to capture 40 s in. It was removed: it decided 1 round in 590, and
it was a second thing to explain in a game about beating the other team.

## Movement tuning

All numbers are in `MoveTuning`. The aim is fast but readable: you can follow an enemy with
your eyes, and a mistake costs speed rather than stopping you dead.

| Number | Value | What it does |
|---|---|---|
| `walkSpeed`, `sprintSpeed` | 4.41, 6.60 m/s | Apex Legends' speeds with a gun out. A sprint crosses the yard's open middle in about 3.3 s |
| `jumpSpeed`, `gravity` | 7.24 m/s, 19.05 m/s² | Apex's jump: 1.38 m high, 0.76 s in the air |
| `slideBoost`, cooldown | +3.81 m/s, 2 s | Apex's boost. A slide is a burst, not a way of life |
| `airWishSpeed` | 0.9 m/s | The small budget that makes Source air control work |
| `airAccelerate` | 12 | How fast that budget fills. Higher feels twitchier |
| `airSoftCap`, scale | 11 m/s, 0.25 | Past 11 m/s strafing gains a quarter as much, so speed stays readable |
| `absoluteMaxSpeed` | 16 m/s | A hard stop for any combination of moves |
| `tapStrafeWindow`, cost | 0.12 s, 4% per tap | Up to about 80 degrees of turn per tap, never a speed gain |
| `wallBounceWindow` | 0.15 s | Long enough to land on purpose, short enough to need it |
| `wallBounceOut`, `wallBounceUp` | 5 m/s, 5.4 m/s | Enough to reach a ledge you couldn't mantle from the ground |
| `mantleJumpForward` | 7.5 m/s | Faster than a sprint, so climbing into a fight doesn't make you a target |
| `superglideSpeed` | 13.72 m/s | Apex's superglide: jump and crouch together at the top of a climb |
| `ropeClimbSpeed`, `ziplineSpeed` | 6.5, 11 m/s | The Packhouse rope takes 1.25 s from the yard to the roof |

`docs/MOVEMENT_AND_GUNPLAY.md` explains each rule. Every movement tech has a test.
[TUNING.md](TUNING.md), "Apex Legends numbers", has where each Apex figure comes from.

## The map: Bananaworks

![Bananaworks from above](bananaworks.png)

![Plan of the yard and of each floor of the Packhouse](bananaworks_plan.png)

A banana packing plant the jungle has taken back, 76 by 52 m, fenced in by a wall of leaves.
The stone is mossy, ivy hangs down the Packhouse, its roof is palm thatch and the ropes are
vines, with rainforest trees, palms and banana plants all round. All of that is drawing only:
nothing in it is solid, it grows outside the fence or flat on walls, and the ferns inside are
too low to hide behind, so the bots' view of the map and yours still agree. It has half-turn symmetry: turn it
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
hole onto the upper floor. It's the fastest way up, and the most exposed.

Upper floor: open floor around the atrium hole. A small room in two corners, each with a
door and an open doorway, looks out of two windows. Crates under each roof hatch make a
staircase up: step, big crate, roof.

Roof: low parapets and air units for cover, the ropes arriving at two gaps in the parapet,
and the hatches dropping back inside.

So the upper floor can be reached from the stairs, from the atrium climb, from the upper windows
and from the roof hatches. Anyone holding it has to watch four directions.

### Doors

Press E to open or close a door in front of you. It swings away from you, or towards you if
someone stands on the far side, and it won't swing or shut into anybody. Doors block shots
and sight, so a shut door is cover and a sound you can't hear yet. Shots break a door after
160 damage (eight Carbine hits up close, ten from across the yard: doors get the same damage falloff
as people). One swing of the banana breaks it at once. A broken door is gone until the next round.

### Movement routes worth learning

- From the rope, jump towards the upper window beside it.
- Bounce off the tank or a container to reach a container roof the bots can't.
- Slide down the stairs and hop out of the slide through the door at the bottom.
- Mantle jump out of the atrium hole to land on the far side in one move.

### How bots play it

`match_sim` plays whole matches between bots with no window. `match_sim 100 1000`:

| Measure | Result |
|---|---|
| Rounds won | west 326, east 284 |
| Matches won | west 61, east 39 |
| Round length | 14.2 s of live play on average |
| How rounds ended | 610 elimination, 0 out of time, 3 draws (the last two fighters trading blasts) |
| Bananas | picked up 630 times, 148 brought all the way back: about one revive every four rounds |
| Where people died | Packhouse ground floor 54%, roof 26%, upper floor 11%, yard 8% |
| Kills by gun | SMG 31%, Carbine 24%, Hand Cannon 18%, Sawn-Off 16%, Scattergun 6%, Longshot 5%, banana under 1% |
| Kills per death while holding it | Sawn-Off 2.22, Longshot 1.59, SMG 1.48, Hand Cannon 0.94, Scattergun 0.73, Carbine 0.61, banana 0.04 (carriers) |
| Distance of hits | half within 8.3 m, 90% within 13.9 m, longest 38 m |
| Longshot | taken in 464 of 613 rounds |
| Moves used | 1489 rope rides, 2356 doors opened, 773 slide hops, 34 wall bounces, 47 rope jumps |
| Bots stuck | 0.27 replans per minute of play across all six bots |

**Is either side better?** Over 2,000 matches, before weapons became free, west
won 49.4% of 11,677 rounds and got 50.4% of first kills, both within chance of 50%.

**Close-range guns win, for bots.** They fight indoors, which suits the Sawn-Off and the SMG, and
bots only pull the Sawn-Off out when they are already close. Check it against people before changing
anything: the Carbine is for the yard, where bots hardly fight.

Bots use doors, stairs, the atrium climb, the ropes and the hatches, but they don't
wall bounce or tap strafe on purpose (the counts above come from them changing direction in
the air), so a skilled person has routes the bots don't. Most bot fights happen on the
Packhouse ground floor because bots all head for it early. People spread out more.

## The guns

Each gun owns a range band, so where you choose to fight decides what you hold.

| Gun | Band | Numbers | Feel |
|---|---|---|---|
| Carbine | 8 m and out: the yard, roof to roof | 20 damage, 640 RPM, 28 rounds | A learnable spray, "the hook". 8 body shots kill |
| SMG | Under 8 m, and useful to 25 m: the floors and the stairs | 13 damage, 1000 RPM, 27 rounds | Shreds up close |
| Scattergun | Under 7 m: doorways, the hatch, the atrium | 9 pellets of 12, 72 RPM, 5 shells | 108 point blank, so two blasts or a blast and a burst |
| Longshot | Anywhere you can see, once you hold it | 95 damage (180 to the head), 48 RPM, 4 rounds, no reload | The power weapon: one per round, on the roof |
| Peashooter | Secondary, under 12 m | 26 damage (52 to the head), 400 RPM semi-automatic, 12 rounds | Three headshots kill. The one you start with |
| Sawn-Off | Secondary, under 5 m | 12 pellets of 10, two shells, 2.2 s reload | An ambush: two blasts and then you're exposed |
| Hand Cannon | Secondary, any range standing still | 55 damage (151 to the head), 140 RPM semi-automatic, 6 rounds | One headshot kills up to 15 m, but every m/s you move adds 0.55 degrees of spread, aimed or not |

Damage drops with distance, and what you hold sets how fast you run. [TUNING.md](TUNING.md) has both
tables and where to change them.

The Scattergun's pellets leave in the same ring every time (a centre pellet, an inner ring
and an outer ring), so close range is about aim, not luck. One blast never kills from full
health, which keeps a doorway ambush beatable: the person who walked in can still
answer. It settles between pumps, so the view is back on target for the next blast. Q swaps
to the last gun you held, so "Scattergun out for the door, Carbine back for the roof" is one key.

### Sights

Aiming brings each gun's own sight to the eye, and the sight is the crosshair: shots go
exactly where it points, recoil included. `src/game/viewmodel.cpp` holds the numbers.

| Gun | Sight | Zoom |
|---|---|---|
| Carbine | Red dot in a wide, thin window | 1.4x |
| SMG | Open irons: a rear notch, and a post between two short wings | 1.25x |
| Scattergun | A wide notch at the back, a bead at the muzzle | 1.15x |
| Peashooter | A notch and a post | 1.2x |
| Sawn-Off | A bead between the barrels | 1.1x |
| Hand Cannon | A notch and a post, larger | 1.3x |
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
the mouse. It takes your primary's place, you run at 85% speed with it out, and after four rounds
it is thrown away and your own gun comes back. Both spawns are the same climb from it, so the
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
(hunt, fight, retreat, regroup, take the Longshot) is decided in `tactics.cpp`; see
[BOT_TACTICS.md](BOT_TACTICS.md). Each bot adds a little noise to its route costs every round, so a
team doesn't always take the same door.

## Tools

    build/bin/match_sim 100              play 100 bot matches and print the numbers above
    build/bin/match_sim --map > map.csv  the map as rows, for:
    python tools/map_plan.py map.csv docs/bananaworks_plan.png
    build/bin/apex_arena --overview docs/bananaworks.png

## What to try next

- Teach the bots to lead and wait with the Longshot, so it is a threat in their hands too.
- Route timing from each spawn to each entrance, from `match_sim`, as a table.
- Teach the bots to wall bounce onto the container roofs, so the tech routes are contested.
- Footsteps that sound different on metal, wood and concrete.
