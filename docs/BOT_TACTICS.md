# How the bots decide

`src/sim/tactics.cpp` decides **what** to do. `src/sim/arena_bot.cpp` works out **how**: the
route, the aim, the keys to press. Bots send the same `Command` a person does, so none of
this gives them extra speed, sight or accuracy.

## The loop

About six times a second, each bot:

1. **Looks.** Fills in a `Situation`: its health, who it can see, what teammates called out,
   the round clock. Nothing a player couldn't know.
2. **Scores** six plans in `scorePlans()`.
3. **Picks** the best in `choosePlan()`, leaning towards the plan it already has.

Aiming and shooting run on every step whatever the plan is, so a retreating bot shoots back.

| Plan | Score | When |
|---|---|---|
| Hunt | 0.30 | Always available: the fallback |
| Pickup | 0.55 | This bot's job is to take the Longshot |
| Rescue | 0.70, 0.95 | It is the closest bot to a teammate's banana and no enemy is in view; carrying one, with the enemy over 16 m away |
| Regroup | 0.60 | Alone, no enemy in view, and fewer teammates alive than enemies |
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

**One rescuer, and not into a trap.** `Match::rescueFor` sends the closest bot to a banana, one per team,
and nobody if an enemy was seen within 9 m of it in the last 3 seconds. A bot that meets an enemy with
the banana in its hands drops it and draws a gun, unless they are far enough away to outrun.

**Going round open doors.** The bots' map of the level knows doorways but not which way a door
has swung. A bot beside an open door used to walk into the back of it. Now, if the leaf is
between it and the next point, it heads for the free end first.

## What the numbers say

`match_sim 100 1000`: bots fight 23% of the time, hunt 59%, go for the Longshot 17%, regroup 0.7% and
retreat 0.3%. They get stuck 0.16 times a minute, all six together. That was 4.9 before three fixes:
a body could wedge against the side of the stairs, open doors weren't walked round, and a bot
standing still to aim was counted as stuck.

The bots were first built around a capture zone, and beat the simpler bots before them only
when it opened early. The zone is gone, and so are the old bots and the code that compared them.

## What it doesn't do yet

- Retreats are about 0.3% of play. Health only comes back after 5 seconds without a hit, and
  most fights are over before that.
- Each bot always brings the same weapons, and never puts its gun away to run faster.
- No crossfires, no holding an angle on purpose, no listening for footsteps.
- No difference in personality between the six bots.

## Changing it

Change a number in `scorePlans()`, then:

    build/bin/tests
    build/bin/match_sim 100               where people die, which guns kill, plans used, stuck bots

In the game, F3 shows every living bot's plan and how often it has been stuck this match.
