// The game's VISIBLE board (2026-11-27). It is not the skeleton's board bones (they do not flip): it is its own actor,
// and its "Flipper" component is the deck seen in game. The Lua reads that component and the skater mesh every frame;
// here the deck is turned into the mesh's component space, the space of the pose and of the move recordings.
// Measured with a probe on 2026-11-27 (regular stance): riding, the Flipper sits at (0, 0, 7.0) with no rotation
// (the skeleton's deck bone at 5.3); a kickflip turns it 360 degrees about its X while the bone stays still.
#pragma once
#include "math.h"

// 2026-12-05: out of a grind the feet follow the visible deck only while its up is within 45 deg of the skater's (the
// mod's post pass, and the editor's DeckFor); upside down in a flip the deck is not turned under them
constexpr float kDeckUprightCos = 0.7071f;
// ... and turns toward it at most this fast (player.cpp; the editor plays the same rule, 2026-12-09)
constexpr float kDeckTurnDegPerS = 720.f;

struct BoardPose {
    float p[3] = {0.f, 0.f, 0.f};   // the deck (Flipper component) in the mesh's component space, cm
    Quat q = QIdent;
};

// 2026-12-05 (owner: BS Smith, the soles went through the deck in game): the deck's surface the shoes stand on, in the
// Flipper's frame, shared by "Feet snap the board" and the editor's board. Measured offline on the game's own
// recordings (the recorded Flipper and feet, figures of 2026-12-05): on the flat part the shoe's sole level (the toe
// bone; on body.glb the sole is 0.1 to 0.4 cm from it) rests 3.8 to 4.2 cm over the Flipper: riding front foot 3.9 to
// 4.05, crouch 4.0, BS Smith 3.8 to 3.9, BS 50-50 / Tail / Blunt / Boardslide 3.9 to 4.4. Before: 2.3 (the editor's
// board, never measured), which put the snapped soles about 1.5 cm into the deck. The game's physics box of the deck
// (ColFlipperMain) has its top at 3.35; its visible mesh was not exported, so the feet are the reference.
// 2026-12-05, set in game (owner): a test at 3.7 (0.3 cm under the feet-based 4.0, toward the physics box) left the flat
// sole at the limit, maybe a hair too low; 3.8 is the value the owner confirmed ("perfect", with kTipHeelUpDrop, pelvis.h).
constexpr float kDeckTopOverFlipper = 3.8f;
// 2026-12-07 (owner, manuals: "raise the foot very slightly", 0.2 cm, then 0.05 cm the same night): the snapped soles
// rest this much over the deck's surface. Only the feet: the deck (kDeckTopOverFlipper, the Studio's drawn board) does
// not move.
constexpr float kSoleOverDeck = 0.05f;
// the deck's profile along its length (x = cm from the deck's middle, + toward the nose): the height of the surface over
// its flat part, and its slope. Past kick*Start the surface bends up over kick*Bend cm (its slope growing evenly), then
// rises kick*Rise cm per cm. 2026-12-05 (owner: in the Studio the back foot did not follow the tail), fitted offline on
// the game's own feet in 24 recordings (riding, crouch, 22 grinds; 3 instants each): the sole's lean along the deck
// (sole normal against the Flipper's up) and the heights of heel and ball, the tail and the nose apart. The tail: back
// feet at x -29.5 to -33 lean 14 to 24 deg (riding 21 to 24, BS 50-50 20, Tail 20 to 23, Five0 / Suski / Salad 18,
// Boardslide 14, Smith 13); the nose: 8 grinds put the front foot at x 29 leaning 7 deg, Noseslide 12 to 18 deg at 32
// to 35. The fits are flat between starts of 22 and 28 cm (robust scores within 3 %); the values below are taken where
// the trucks' mounts end (about 25 cm). Before (16:12): from 30 cm with a 2 cm bend, fitted on ball heights only (the
// back foot slid to the middle then kept the tail's lean on a flat deck in the Studio); before that the editor's guess.
// Not measured: the visible deck's mesh (not exported); feet that do not press the deck add noise (riding back ball 0.9
// cm under this surface at x -33, BS Smith back ball 1 cm under it at -31).
constexpr float kNoseStart = 26.f, kNoseBend = 8.f, kNoseRise = 0.44f;
constexpr float kTailStart = 24.f, kTailBend = 9.5f, kTailRise = 0.44f;
inline float DeckKick(float x) {
    const float a = x < 0.f ? -x : x, x0 = x < 0.f ? kTailStart : kNoseStart, w = x < 0.f ? kTailBend : kNoseBend;
    const float r = x < 0.f ? kTailRise : kNoseRise, e = a > x0 ? a - x0 : 0.f;
    return r * (e < w ? e * e / (2.f * w) : e - 0.5f * w);
}
inline float DeckKickSlope(float x) {
    const float a = x < 0.f ? -x : x, x0 = x < 0.f ? kTailStart : kNoseStart, w = x < 0.f ? kTailBend : kNoseBend;
    const float r = x < 0.f ? kTailRise : kNoseRise, e = a > x0 ? a - x0 : 0.f;
    const float s = r * (e < w ? e / w : 1.f);
    return x < 0.f ? -s : s;
}

constexpr int kBoardValues = 17;           // numbers the Lua sends, in the order below
constexpr double kBoardMaxDist = 200.0;    // cm from the skater mesh: farther is a loose or a stale board

// in: mesh position (3), mesh rotation quaternion x y z w (4), mesh scale (3), deck position (3), deck quaternion (4),
// all in world space. false (why says it in a few words) if a value is not finite, a quaternion is not a unit one,
// the mesh is scaled (not seen in game: the conversion would be wrong) or the deck is too far from the skater.
bool BoardInMesh(const double in[kBoardValues], BoardPose& out, const char*& why);
