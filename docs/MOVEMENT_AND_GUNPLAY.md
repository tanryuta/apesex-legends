# Movement and gunplay

How the movement and the spray patterns work, and why. Every number named here lives in
`MoveTuning` (`src/sim/movement.hpp`) or `WeaponDef` (`src/sim/weapon.hpp`), so you can
change the feel without touching the logic. The patterns and values are original to this
project; they are written in the spirit of fast hero shooters, not copied from one.

## The goal

Movement should reward skill without punishing small timing errors. Gunplay should be
learnable: if you aim down sights and hold the trigger, the gun does exactly the same thing
every time, so pulling against it is a skill you can practise.

## Movement

The order inside `updateMovement` matters, so here it is step by step:

1. **Jump input.** Jump is a *press*, not a hold. Holding space jumps once. A press is kept
   for `jumpBuffer` (0.12 s), so pressing slightly before you land still jumps on the
   first step back on the ground. That is what makes slide-hops reliable.
2. **Coyote time.** For `coyoteTime` (0.10 s) after running off a ledge you can still jump.
   Without it, a jump pressed one frame late does nothing and feels like a bug.
3. **Stance and slide.** Pressing crouch at `slideMinSpeed` or more, or *landing* with
   crouch held, starts a slide with a speed boost. The boost has a 2 s cooldown, so hopping
   keeps your speed but can't grow it forever.
4. **Acceleration**, which depends on what you are doing:
   - **Sliding:** friction removes a fixed `slideFriction` (4 m/s per second). On a ramp,
     the part of gravity that runs along the slope pushes you downhill:
     `g * slideSlopeGravity * n.y * (n.x, n.z)` for a slope with unit normal `n`. Friction
     is a fixed amount rather than a fraction on purpose: a fraction grows with speed, so
     it would always win and no slope could ever speed you up. You can steer a little
     (`slideSteer`), but steering only turns you; it never adds speed.
   - **In the air:** you can add up to `airSpeedCap` along the direction you press. On its
     own that allows Quake-style air strafing, where turning while strafing gains speed
     without limit. So the result is capped at `max(speed before, airSpeedLimit)`: you can
     turn in the air and keep your speed, but you can't build speed there.
   - **On the ground:** you accelerate towards your walk, sprint or crouch speed. If you are
     *faster* than that (you just landed from a slide-hop), the extra bleeds off at
     `overspeedDecay` instead of vanishing in one step. Momentum feels like momentum.
5. **Collision**, one axis at a time, so you slide along walls. Two additions:
   - **Step-up:** a box edge up to `maxStepUp` (0.35 m) above your feet is stepped onto,
     which is how you walk off the top of a ramp onto the platform.
   - **Ramps** are their own shape (`Ramp` in `geometry.hpp`), because boxes can't slope.
     The feet are put on the slope after the vertical move, and `groundSnap` keeps you on it
     while running downhill instead of bouncing down in tiny falls. A ramp's tall side
     blocks you like a wall.
6. **Mantle.** In the air, holding forward, against a ledge whose top is 0.5 to 1.7 m above
   your feet, with room to stand on top: you climb. The climb is scripted (straight up, then
   forward, then you leave with `mantleExitSpeed`), ignores gravity and input, and you can't
   shoot during it.

### Things to try

- Sprint, slide, and jump on the first frame you land, holding crouch: speed stays above a
  sprint for as long as you keep the rhythm.
- Slide down one of the ramps to the centre platform and compare the speedometer with a
  slide on flat ground.
- Jump at the crates or the low walls while holding W.
- Set `airSpeedLimit` to 99 and try to gain speed by strafing in the air. That's the Quake
  behaviour the cap removes. Which do you prefer, and why?

## Gunplay

### Patterns are written as strokes

A pattern is a list of strokes: "7 shots climbing hard, 7 drifting right, 7 swinging back
left past the centre, 7 settling". `buildPattern` expands them to one kick per shot, so the
table always covers the whole magazine. Writing it this way keeps it readable, and you can
describe it to a player in one sentence.

| Gun | Name | Shape |
|---|---|---|
| Carbine | The hook | hard climb, drift right, swing back left past centre, gentle settle |
| SMG | The zigzag | short climb, then left, right, left, right with less climb each time |

`patternPoint(def, n)` is where shot `n` lands relative to the crosshair if you don't pull
against it. Press **P** in game to draw it. The big dot is your next shot. Pull the mouse
the opposite way to stay on target. Your shots also leave marks on walls for 8 seconds,
which is the classic way to practise a spray.

### Why aimed shots repeat exactly

Three things could make a spray differ from one magazine to the next, and each is removed:

1. **Random spread.** Aiming down sights has none (`adsSpread = 0`). Hip fire keeps a random
   cone, half size for the first shot of a burst (`firstShotHipScale`) and 1.6x in the air.
2. **Recovery during the spray.** The view only drifts back once you have stopped firing for
   `recoveryDelay` (0.15 s, longer than either gun's time between shots). While the trigger
   is held nothing pulls the view, so shot `n` is always at `patternPoint(n)`.
3. **Frame rate.** The simulation always takes 1/60 s steps, so 30 FPS and 240 FPS produce
   the same spray.

Stop firing for `patternReset` (0.3 s) and the pattern starts again from the first shot.

### What the tests prove

`tests/tests.cpp` fires whole magazines on an empty field and checks that every aimed shot
lands on `patternPoint` to within 0.001 degrees, that two different random seeds give
bit-for-bit identical sprays, that a second spray after a pause matches the first, and that
hip fire is random but the first shot stays inside the tighter cone.

## What changed in the balance simulator

Aimed shots used to have random spread, which is what stopped the SMG winning at long range.
With exact aimed shots, and before Exercise 2 (damage falloff) is written, the SMG wins at
every distance. With Exercise 2 written, the Carbine wins again at 40 m and beyond. Run
`balance_sim` before and after your Exercise 2 to see it; the numbers are a good starting
point for `docs/BALANCE.md` in Step 4.

## Cost

The new movement adds about 2 microseconds per step with 12 fighters (8.7 to 10.6 µs,
measured on Linux with `-O2`), against a budget of 16,700 µs per step.
