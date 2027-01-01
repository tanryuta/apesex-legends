#pragma once
#include <vector>

#include "geometry.hpp"

namespace sim {

// One step of intent. A person fills it in from the keyboard and mouse, a bot fills it
// in from code. The simulation cannot tell which, so both obey exactly the same rules.
struct Command {
    float forward = 0, strafe = 0;  // -1 to 1
    float yaw = 0, pitch = 0;       // where to aim, radians
    bool jump = false, crouch = false, sprint = false;  // held, not "just pressed"
    bool fire = false, ads = false, reload = false;
    bool use = false;               // held: open doors, grab ropes, plant and defuse
    int selectWeapon = -1;          // -1 keeps the current one
    int choose = -1;                // in the loadout phase: a weapon to carry, or -1
};

// Every number that changes how movement feels, in one place. docs/MOVEMENT_AND_GUNPLAY.md
// explains what each group does and why it has the value it has.
struct MoveTuning {
    // Speeds are Apex Legends' own, with a gun out (docs/MOVEMENT_AND_GUNPLAY.md gives the
    // source): 173.5, 260 and 80 units a second at one inch a unit. Holstered, Apex moves 15%
    // faster, which is the banana's runSpeed. Marked "est." where no published figure was found.
    // Running
    float walkSpeed = 4.41f;
    float sprintSpeed = 6.60f;
    float crouchSpeed = 2.03f;
    float adsSpeedScale = 0.6f;  // est.
    float groundAccel = 55;      // m/s^2 towards the speed you are asking for
    float overspeedDecay = 4.0f; // per second; how fast speed above your run speed bleeds off

    // Jumping
    float jumpSpeed = 7.24f;     // 285 units a second
    float gravity = 19.05f;      // est.: 750 units a second squared, the Source-family value
    float coyoteTime = 0.10f;    // you can still jump this long after running off a ledge
    float jumpBuffer = 0.12f;    // a jump pressed this long before landing still happens

    // In the air: Source-engine air acceleration. You can only add speed along the direction
    // you press up to airWishSpeed, which is small. Pressing to the side while turning the
    // mouse the same way keeps that direction fresh, so speed builds: air strafing.
    float airWishSpeed = 0.9f;   // like the "30 units" of Source, in metres per second
    float airAccelerate = 12;    // like sv_airaccelerate: how fast that small budget fills
    float airSoftCap = 11;       // above this, air strafing gains only airSoftCapScale as much
    float airSoftCapScale = 0.25f;

    // Tap strafing: a fresh press of forward in the air, at speed, lets you swing your
    // momentum towards where you are now pressing for a moment. Each tap costs a
    // little speed, so it redirects but never accelerates.
    float tapStrafeWindow = 0.12f;  // seconds a tap keeps steering
    float tapStrafeTurnRate = 12;   // radians per second, about 690 degrees
    float tapStrafeMinSpeed = 5;    // slower than this and air strafing is enough
    float tapStrafeCost = 0.04f;    // fraction of speed lost per tap

    // Wall bounce: jump just after hitting a wall in the air and you bounce off it.
    float wallBounceWindow = 0.15f; // seconds after the hit
    float wallBounceMinImpact = 1.5f;  // m/s into the wall; brushing along it doesn't count
    float wallBounceOut = 5.0f;     // at least this fast away from the wall
    float wallBounceKeep = 0.85f;   // of the speed you hit it with
    float wallBounceUp = 5.4f;
    float wallBounceMinSpeed = 8.89f;   // whole speed of a bounce: 350 to 484 units a second
    float wallBounceMaxSpeed = 12.29f;

    // Sliding
    float slideMinSpeed = 5.5f;  // must be moving this fast to start a slide
    float slideBoost = 3.81f;    // 150 units a second
    float slideMaxSpeed = 10.16f;  // the boost never pushes you past this: 400 units a second
    float slideFriction = 4.0f;  // m/s of speed lost per second
    float slideEndSpeed = 3.0f;
    float slideBoostCooldown = 2;
    float slideSlopeGravity = 1.6f;  // 1 = slopes pull as hard as real gravity; games exaggerate
    float slideSteer = 6;        // m/s^2 of sideways steering while sliding

    // Slopes and ledges
    float groundSnap = 0.3f;     // stay stuck to a slope that drops this much in one step
    float maxStepUp = 0.35f;     // walk onto a ramp's side only if it is this low
    float mantleMinHeight = 0.5f;   // ledge height above your feet
    float mantleMaxHeight = 1.7f;
    float mantleReach = 0.5f;    // how far ahead of you a ledge can be
    float mantleClimbSpeed = 5.72f; // m/s up: 225 units a second
    float mantleExitSpeed = 4.0f;   // m/s forward when the climb ends
    // Mantle jump: jump near the top of a climb, holding forward, to launch over the ledge.
    // Let go of forward and jump early in a climb instead, and you wall bounce off it.
    float mantleJumpWindow = 0.45f; // metres below the top where it works
    float mantleJumpForward = 7.5f;
    float mantleJumpUp = 4.6f;
    // Superglide: jump and crouch together (in the same step, or one straight after the other)
    // at the top of a climb, and you launch over the ledge far faster than a mantle jump.
    float superglideSpeed = 13.72f; // about 540 units a second
    float superglideUp = 3.0f;      // est.
    float superglideWindow = 0.025f;  // seconds between the two presses: one step at 60 a second

    // Ropes and ziplines
    float ropeClimbSpeed = 6.5f;    // vertical ropes always carry you up
    float ziplineSpeed = 11;
    float ropeReach = 1.1f;         // how close your chest must be to grab it
    float ropeHang = 1.05f;         // feet hang this far below the rope
    float ropeSideOffset = 0.35f;   // you hang beside a climbing rope, not inside it, so your
                                    // eyes are clear of it and you can look and shoot all round
    float ropeJumpUp = 5.0f;
    float ropeJumpOut = 5.5f;       // along where you look, when you jump off
    float ropeRegrab = 0.5f;        // seconds before you can grab a rope again

    float eyeLagRate = 18;      // per second; how fast eyeLag shrinks
    float absoluteMaxSpeed = 16;
};

// A move that only skilled play triggers. The game flashes its name on screen.
enum class Tech { None, SlideHop, TapStrafe, WallBounce, MantleJump, RopeJump, Superglide };

struct Body {
    Vec3 position;  // centre of the feet
    Vec3 velocity;
    bool grounded = false, crouched = false, sliding = false;
    bool crouchHeldBefore = false, groundedBefore = false, jumpHeldBefore = false;
    float boostCooldown = 0;
    float sinceGrounded = 1000;  // seconds; 0 while standing on something
    float jumpQueued = 0;        // seconds left on a buffered jump press
    bool jumpedSinceGround = false;
    float slideTime = 0;         // seconds into the current slide
    float speedScale = 1;        // for the weapon in hand: WeaponDef::runSpeed
    int rampUnder = -1;          // index of the ramp you stand on, or -1

    // Mantling: a short scripted climb that ignores input and gravity.
    bool mantling = false;
    float mantleTopY = 0;
    Vec3 mantleDirection;
    float mantleForwardLeft = 0;
    float mantleEntrySpeed = 0;  // how fast you were going when the climb started
    float sinceCrouchPress = 1000;  // seconds, for superglides
    float sinceMantleJump = 1000;
    bool crouchPressHeld = false;

    // Wall contact, for wall bounces
    Vec3 wallNormal;             // points out of the wall you last hit hard
    float sinceWallHit = 1000;
    float wallImpact = 0;
    Vec3 lastBounceNormal;       // the same wall twice in a row doesn't bounce
    bool bouncedSinceGround = false;

    // Tap strafing
    int moveKeysBefore = 0;      // bit mask of the movement keys held last step
    float tapStrafeLeft = 0;

    // Ropes
    int rope = -1;               // index of the rope you are riding, or -1
    float ropeT = 0;             // 0 at its first end, 1 at its second
    float ropeDirection = 1;     // +1 rides towards the second end
    float ropeCooldown = 0;
    Vec3 ropeSide;               // which side of a climbing rope you hang on (flat, unit), or zero
    bool useHeldBefore = false;

    // The latest skill move and a count, so the game can notice a new one.
    Tech lastTech = Tech::None;
    int techCount = 0;

    static constexpr float kHalfWidth = 0.4f;
    static constexpr float kStandHeight = 1.8f;
    static constexpr float kCrouchHeight = 1.15f;

    // Some moves change the body's position or height in a single step: crouching, stepping up
    // a lip, grabbing a rope. `eyeLag` is how far the eye still is from where it belongs
    // afterwards. It shrinks to nothing in about a tenth of a second, so the view glides.
    Vec3 eyeLag;

    float height() const { return crouched ? kCrouchHeight : kStandHeight; }
    // Shots leave from here and the camera sits here, so they always agree.
    Vec3 eye() const { return position + Vec3{0, height() - 0.15f, 0} + eyeLag; }
    // The height others see and shoot at. It follows the eye, so nobody's hit box drops
    // before their model does.
    float visibleHeight() const { return height() + eyeLag.y; }
    Box bounds() const { return boundsWithHeight(height()); }
    Box boundsWithHeight(float h) const {
        return boxAt(position, 2 * kHalfWidth, h, 2 * kHalfWidth);
    }
};

void updateMovement(Body& body, const Command& cmd, const std::vector<Box>& solids,
                    const std::vector<Ramp>& ramps, const std::vector<Rope>& ropes,
                    const MoveTuning& tuning, float dt);

inline void updateMovement(Body& body, const Command& cmd, const std::vector<Box>& solids,
                           const std::vector<Ramp>& ramps, const MoveTuning& tuning, float dt) {
    updateMovement(body, cmd, solids, ramps, {}, tuning, dt);
}

// Where your off-hand holds the rope you are riding: a hand's width above your eyes, on the
// rope itself, so in first person it shows near the top of the view. Drawing only: riding
// never depends on it.
inline constexpr float kHandAboveEye = 0.15f;
Vec3 ropeHandhold(const Rope& rope, Vec3 eye);
Vec3 ropeHandhold(const Rope& rope, const Body& body);

// The same, for places with no ramps.
inline void updateMovement(Body& body, const Command& cmd, const std::vector<Box>& solids,
                           const MoveTuning& tuning, float dt) {
    updateMovement(body, cmd, solids, {}, tuning, dt);
}

}  // namespace sim
