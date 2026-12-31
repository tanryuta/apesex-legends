# How the bots decide

`src/sim/tactics.cpp` decides **what** to do. `src/sim/arena_bot.cpp` works out **how**: the
route, the aim, the keys to press. Bots send the same `Command` a person does, so none of
this gives them extra speed, sight or accuracy.

## The loop

About six times a second, each bot:

1. **Looks.** Fills in a `Situation`: its health, who it can see, what teammates called out,
   the HUD. Nothing a player couldn't know.
2. **Scores** six plans in `scorePlans()`.
3. **Picks** the best in `choosePlan()`, leaning towards the plan it already has.

Aiming and shooting run on every step whatever the plan is, so a retreating bot shoots back.

| Plan | Score | When |
|---|---|---|
| Hunt | 0.30 | Always available: the fallback |
| Pickup | 0.55 | This bot's job is to take the Longshot |
| Regroup | 0.60 | Alone, no enemy in view, and fewer teammates alive than enemies |
| Zone | 0.50, 0.58, 0.90 | Opening within 8 s or open; held by us; held by them |
| Fight | 0.60 | Enemy in view. +/-0.10 per player ahead or behind, +0.25 if they are under 60% health, +0.20 under 5 m |
| Retreat | 0.75 | Outnumbered, under 60% health, cover within 4 m. More if hurt, less if they are hurt too |

## Decisions, and why

**Scores instead of a chain of ifs.** With if/else, every new rule means rethinking the order
of all the others. With scores, a new plan is one line, and each opinion is a number you can
argue with. This is called utility AI.

**A lean towards the current plan.** Two close scores would otherwise swap constantly and the
bot would dither in a doorway. A rival must be 0.08 better, or 0.25 in the first 0.6 s.

**Dijkstra for cover, not the nearest box.** The search spreads out from the bot by walking
distance and stops at the first point no enemy can see. "Near" therefore means near on foot,
not through a wall. It never goes towards the enemy.

**Short, rare retreats.** The first version ran up to 16 m whenever it was hurt, and lost
to the old bots. A fight takes about a second, so a long run is a death with your back
turned, and leaving an even fight makes a teammate's one on one a one on two.

**Regroup only when behind.** Always sticking together won 54% of rounds, but moved 95% of
deaths to the roof, because all three followed the bot climbing for the Longshot. Winning
more is not the goal; being good to play against is. A test now guards against this.

**Hold the zone.** The old bots lost their order to stand in the zone the moment they held
it, so they walked out of their own capture. Now each bot has its own spot in the zone and
dodges around it while fighting.

## What the numbers say

`match_sim --versus 150 70000`: new bots against old, 300 matches, every seed played from
both sides. The other columns are 100 matches with seeds from 1000, the same bots on both teams.

| Zone opens at | New bots' share of rounds | Won by capture, old bots | Won by capture, new bots |
|---|---|---|---|
| 40 s (now) | 49.1% +/- 2.3 | 5 of 587 | 2 of 580 |
| 20 s | 52.9% +/- 2.3 | 5 of 595 | 19 of 598 |
| 12 s | 55.9% +/- 2.3 | 23 of 583 | 99 of 580 |

These were measured when every bot carried all three guns. With loadouts (two guns each) and
the zone at 40 s, `--versus 100 80000` gives the new bots 55.4% +/- 2.9.

So in that first test the new bots were **no stronger when the zone opened at 40 s**, because half of rounds are
over in 12 s and most of the new behaviour is about the zone. The earlier it opens, the more
it shows. At 12 s, though, the Scattergun takes 48% of kills (26% at 40 s).

Bots also get stuck half as often: 2.8 times a minute, from 5.7. The worst spots left are the
stairwells near (4, -6) and (-6, 4).

## What it doesn't do yet

- Retreats are about 0.2% of play. Health only comes back after 5 seconds without a hit, and
  most fights are over before that.
- Bots buy at the start of the buy phase and then stand still; they never save on purpose.
- No crossfires, no holding an angle on purpose, no listening for footsteps.
- No difference in personality between the six bots.

## Changing it

Change a number in `scorePlans()`, then:

    build/bin/tests
    build/bin/match_sim --versus 150      did it get stronger?
    build/bin/match_sim 100               and is it still good? (where people die, guns, plans)
    build/bin/match_sim --zone 20 100     the same, with another zone time
