# Game modes

Three ways to play the same 3v3 on Bananaworks. Pick one from **Play 3v3** (or **Watch the
bots**) on the main menu, or start one straight away with `--mode arena`, `--mode tdm` or
`--mode snd`. The rules are in `src/sim/match.cpp`, the numbers in `DeathmatchRules` and
`DemolitionRules` in `src/sim/match.hpp`, and every rule below has a test in
`tests/test_modes.cpp`.

## Arena

The mode the game started with, unchanged.

- Each round opens with 10 seconds in your spawn room to pick weapons.
- One life a round. Knock out the whole other team to win it.
- Knocked out, you become a banana. A teammate can carry it home to bring you back (see
  [TUNING.md](TUNING.md), "Bringing teammates back").
- Out of time (90 s), the team with more health left wins the round.
- First to 4 rounds.

## Team deathmatch

One long fight with respawns.

- 10 seconds of loadout at the start, then no more rounds.
- Every knockout of an enemy scores 1 for your team. **First team to 50 wins.** If 10 minutes
  pass first, the team with more knockouts wins, or it is a draw.
- Knocked out, you come back at your own spawn after **4 seconds**, or sooner if a teammate
  carries your banana home.
- Coming back, you can't be hurt for **2 seconds**, or until you shoot or swing: enough to get out
  of the spawn, not enough to fight from it.
- Change weapons any time you stand in your spawn room: the loadout key opens the menu there.
- The Longshot first appears 20 seconds in. 30 seconds after whoever took it loses it (knocked
  out, or it runs dry), a new one is on the roof.

## Search and destroy

Rounds with sides: one team attacks, the other defends.

- Two sites, **A** in the north yard behind the long container and **B** its twin in the south.
  Both lie on the line halfway between the spawns, so neither team is closer to either site.
  Each is a painted 7 x 6 m square with a post at each corner.
- One attacker starts each round carrying **the charge**, a different one each round.
- **Planting:** stand still on a site with the charge and hold E for **4 seconds**. Letting go,
  moving, shooting or being knocked out starts it again.
- Knocked out while carrying it, the charge drops to the floor where you were. Any attacker who
  walks over it picks it up. Defenders can't.
- Once planted, the fuse runs **40 seconds**, ticking faster towards the end.
- **Defusing:** a defender stands still beside it (within 1.6 m) and holds E for **7 seconds**.
  Letting go starts it again.
- The attackers win the round if the charge goes off, or if every defender is knocked out.
- The defenders win if they defuse it, if every attacker is knocked out before the plant, or if
  100 seconds pass with no plant. After the plant, knocking out the attackers isn't enough: the
  charge must still be defused.
- West attacks for the first 4 rounds, then the sides swap (and swap again every 4 rounds after
  that). **First to 5 rounds.**
- Teammates can still carry your banana home to bring you back, but spawn is a long way from the
  sites.

## What the bots do

- **Team deathmatch:** the same lanes as Arena. Their lanes go by how long each bot has been alive,
  since the round clock never restarts.
- **Search and destroy:** the attacking bots pick a site at random each round and go there
  together; the carrier goes to plant. The nearest attacker picks up a dropped charge. Before a
  plant, one defender holds A, one holds B and one roams. After it, the nearest defender goes to
  defuse and the others go to the charge. Carrying, planting and defusing beat regrouping and an
  even fight at range, but not a fight up close.

## Measured (match_sim)

`match_sim 20 --mode snd` and `match_sim 6 --mode tdm`, from this change:

- Search and destroy: 86 rounds to 80 for west and east. Rounds last about 16 s, nearly all
  ended by knockouts; bots planted 15 times in 166 rounds. 3v3 fights in the open yard decide most
  rounds before anyone reaches a site. The sites have no cover of their own; a few crates on each
  would make plants more common, but would also change Arena, so they aren't added.
- Team deathmatch: matches reach 50 in about 4 minutes, scores close (for example 50 to 46).

None of this has been seen in the game window yet: the game was built and tested without a
display. The rules have unit tests; the screens do not.
