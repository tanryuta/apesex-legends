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
   - **In the air:** Source-engine air acceleration (`PM_AirAccelerate` in Quake and
     Half-Life). Only the part of your velocity *along the direction you press* counts, and
     that part can only be raised to `airWishSpeed` (0.9 m/s, like the "30 units" of Source).
     Press straight ahead at speed and nothing happens, because you are already far past
     0.9 m/s in that direction. Press to the side while turning the mouse the same way and
     every step finds fresh room in a new direction: that is air strafing, and it builds
     speed. Above `airSoftCap` (11 m/s) gains are scaled by `airSoftCapScale`, so a long
     strafe chain tops out instead of running away. Section "Movement tech" below has the
     tricks built on top of this.
   - **On the ground:** you accelerate towards your walk, sprint or crouch speed. If you are
     *faster* than that (you just landed from a slide-hop), the extra bleeds off at
     `overspeedDecay` instead of vanishing in one step. Momentum feels like momentum.
5. **Collision**, one axis at a time, so you slide along walls. Two additions:
   - **Step-up:** a box edge up to `maxStepUp` (0.35 m) above your feet is stepped onto,
     which is how you walk off the top of a ramp onto the platform.
   - **Ramps** are their own shape (`Ramp` in `geometry.hpp`), because boxes can't slope.
     The feet are put on the slope after the vertical move, and `groundSnap` keeps you on it
     while running downhill instead of bouncing down in tiny falls. A ramp's tall side
     blocks you like a wall. If you walk off that side you slide clear of it as you fall
     (`slipOffRamps`).
6. **Mantle.** In the air, holding forward, against a ledge whose top is 0.5 to 1.7 m above
   your feet, with room to stand on top: you climb. The climb is scripted (straight up, then
   forward, then you leave with `mantleExitSpeed`), ignores gravity and input, and you can't
   shoot during it.

7. **The eye** (`eyeLag`). Crouching, sliding, stepping onto a crate edge and grabbing a rope all
   move your body in one step, because hit boxes should change at once. The camera doesn't: the
   difference is kept in `eyeLag` and fades out at `eyeLagRate`, 95% of it in a sixth of a second.
   Shots leave from the eye, so what you see is what you shoot from.

### Things to try

- Sprint, slide, and jump on the first frame you land, holding crouch: speed stays above a
  sprint for as long as you keep the rhythm.
- Slide down one of the ramps to the centre platform and compare the speedometer with a
  slide on flat ground.
- Jump at the crates or the low walls while holding W.
- Jump off a ramp, hold D and turn the mouse smoothly right. Watch the speedometer climb.
  Then set `airSoftCapScale` to 1 and see how far it goes without the soft cap.

## Movement tech

These are the moves strong players use in hero shooters and arena shooters. Each one is a
rule in `updateMovement` with its own numbers in `MoveTuning`, and each one has a test in
`tests/test_movement.cpp`. The game flashes the move's name when you pull one off.

| Move | How | The rule |
|---|---|---|
| Bunny hop | Jump on the step you land | A buffered jump fires before ground acceleration, so you skip ground friction entirely and keep your air speed |
| Air strafe | Hold A or D, turn the mouse the same way | Source air acceleration, above |
| Slide hop | Sprint, slide, jump, land holding crouch | Landing with crouch held starts a new slide; the boost has a cooldown |
| Tap strafe | In the air at speed, tap W (or scroll up) and turn | A fresh press of forward, at 5 m/s or more and 20 degrees or more off your flight path, swings your velocity towards where you now press for `tapStrafeWindow` (0.12 s) at `tapStrafeTurnRate` (690 degrees per second). It costs `tapStrafeCost` (4%) of your speed each tap, so it redirects and never accelerates. Only forward triggers it, so A and D stay free for air strafing |
| Wall bounce | Jump within `wallBounceWindow` (0.15 s) of hitting a wall hard | Keeps your speed along the wall, replaces your speed into it with a push away (at least `wallBounceOut`, or 85% of the hit), and adds `wallBounceUp`. The same wall twice in a row doesn't bounce until you land, or you could climb any wall |
| Mantle bounce | Jump at a ledge, then let go of W and jump as the climb starts | The same wall bounce, using the speed you had when the climb began |
| Mantle jump | Hold W and jump in the last `mantleJumpWindow` (0.45 m) of a climb | Pops you over the ledge at `mantleJumpForward` (7.5 m/s) with a small hop, instead of the slow scripted finish |
| Superglide | In the same window, press jump and crouch together: the same step, or crouch one step before or after the jump | Launches you over the ledge at `superglideSpeed` (13.72 m/s, Apex's 540 units a second) with a low hop. At 60 steps a second the window is one step, about 17 ms: more forgiving than Apex, where it is one frame of the display |
| Rope climb | Press E near a rope | Carries you up at 6.5 m/s and steps you off at the top like a mantle. Ziplines carry you towards the end you face |
| Rope jump | Jump while on a rope | Keeps some of the ride's speed and throws you where you look: from the Packhouse rope you can jump straight into the upper window |

Why tap strafing is a *designed* rule here: in the games it comes from, it fell out of
quirks in how air acceleration was computed. A small game doesn't have those quirks, so it
has to say exactly what a tap does, how much it costs and when it can't be used. That also
makes it testable: the test turns 90 degrees with one tap and checks the 4% cost.

Since January 2027 the speeds, jump, slide boost, climb and wall bounce are Apex Legends'
own, converted from its published velocities; [TUNING.md](TUNING.md), "Apex Legends numbers",
has each one, its source, and which are estimates.

## Gunplay

Two things make shooting feel like Apex (both in [TUNING.md](TUNING.md), "Shooting feel"):

- **Raising the sight takes time.** `Fighter::aim` climbs from 0 to 1 over the weapon's
  `adsSeconds`, and the hip-fire cone shrinks with it. The camera zooms from the same number, so
  what you see and where shots go always agree.
- **Being hit makes you flinch.** Each hit kicks your view up a little, by damage, and it drifts
  back the way recoil does. Trading shots costs the one being hit some aim.


### Patterns are written as strokes

A pattern is a list of strokes: "7 shots climbing hard, 7 drifting right, 7 swinging back
left past the centre, 7 settling". `buildPattern` expands them to one kick per shot, so the
table always covers the whole magazine. Writing it this way keeps it readable, and you can
describe it to a player in one sentence.

| Gun | Name | Shape |
|---|---|---|
| Carbine | The hook | hard climb, drift right, swing back left past centre, gentle settle |
| SMG | The zigzag | short climb, then left, right, left, right with less climb each time |
| Longshot | The bolt | one hard kick per shot; four shots and it's gone |
| Peashooter, Sawn-Off, Hand Cannon | One kick each | One shot per click, so there is no spray to learn, only a kick to wait out |
| Scattergun | The pump | one big kick per blast that settles before the next; 9 pellets in a fixed ring (`pelletOffset`) |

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

`tests/test_gunplay.cpp` fires whole magazines on an empty field and checks that every aimed shot
lands on `patternPoint` to within 0.001 degrees, that two different random seeds give
bit-for-bit identical sprays, that a second spray after a pause matches the first, and that
hip fire is random but the first shot stays inside the tighter cone.

### Distance and weight

A hit keeps all its damage up to a gun's `falloffStart`, then loses it in a straight line until
`falloffEnd` (`falloffMultiplier`). What you hold sets how fast you run (`runSpeed`, passed to the
movement as `Body::speedScale`). Both are listed in [TUNING.md](TUNING.md).

## Cost

The new movement adds about 2 microseconds per step with 12 fighters (8.7 to 10.6 µs,
measured on Linux with `-O2`), against a budget of 16,700 µs per step.
