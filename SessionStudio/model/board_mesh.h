// Session Studio -- the skateboard of the 3D view (PLAN-MANNEQUIN stage 2, 2026-11-26): built from the board bones
// of the pose (SKXX_SkateSkel_*), so it moves as the game's board did in the recording. Not editable, not pickable.
//
// Measured on the user's figures (2026-11-26): deck bone = deck frame (X towards the nose = front truck, Y across,
// Z up), at 5.4 cm while riding; trucks at +-21.3 cm along X, 1 cm under the deck bone; wheel centres at +-23.4 / +-8.2
// cm, 2.7 cm above the ground (wheel radius); toe bones 9-12 cm high, so the grip is about 4 cm above the deck bone.
// Old figures (before positions were recorded, e.g. Manual) have the board rotations but no positions: the board is then
// rebuilt rigidly from the deck's rotation and set on its lowest wheels.
#pragma once
#include "mannequin.h"
#include "body_model.h"
#include <string>
#include "../../SessionAnimLoader/Native/src/board.h"
#include "../../SessionAnimLoader/Native/src/pelvis.h"

struct BoardRig {
    int root = -1, deck = -1;
    int truck[2] = {-1, -1};               // front, back
    int wheel[4] = {-1, -1, -1, -1};       // FL, FR, BL, BR
    bool ok = false;                        // the deck bone exists
};
BoardRig BuildBoardRig(const SkeletonFile& s);

// colours (R | G << 8 | B << 16 | A << 24)
constexpr uint32_t kBoardGrip = 0xFF2E2B2Au, kBoardUnder = 0xFF3C64C8u, kBoardWood = 0xFF78A0C8u;
constexpr uint32_t kBoardMetal = 0xFFB4ACA8u, kBoardWheel = 0xFFD2E6F0u, kBoardNose = 0xFFE6E6E6u;

// the Flipper over the deck bone, see BuildRealBoardMesh below
constexpr float kFlipperAboveDeckBone = 1.7f;
// deck geometry in deck bone space (cm): the skeleton's board bones (figures without the recorded board)
constexpr float kDeckTop = 4.0f, kDeckThick = 1.2f, kDeckHalfWidth = 10.25f, kDeckHalfLength = 39.75f;
constexpr float kWheelRadius = 2.7f;

// the board for pose cs. positionsRecorded: the figure holds the board bone positions (EditorDoc::OriginPos of the
// deck bone). false (nothing drawn) when the deck bone is absent or not finite. deckTop: the grip over the deck bone
// (kDeckTop; for the recorded board see BuildRealBoardMesh).
bool BuildBoardMesh(const BoardRig& r, const std::vector<FTr>& cs, bool positionsRecorded, Mesh& out, float deckTop = kDeckTop);

// 2026-11-27: the game's visible board as recorded (BoardPose = its "Flipper" component). Trucks and wheels are rigid:
// they were not measured. While riding, the Flipper sits at 7.0 cm and the skeleton's deck bone at 5.3 (probe of
// 2026-11-27), so the dimensions above are lowered by 1.7 cm: derived from those two numbers, wheels at -0.1 cm.
// 2026-12-05: its grip is the surface the feet snap to (board.h, kDeckTopOverFlipper: measured on the game's recorded
// feet, then set in game), so the Studio shows the shoes on the deck as the game does; it was 2.3 (an estimate).
bool BuildRealBoardMesh(const BoardPose& board, int deckBone, Mesh& out);

// 2026-12-09 (owner): the game's own board model, read from board.glb next to the editor (exported from the game's
// SKXX_SkelMesh_Full; never in Git or a package). When present it replaces the drawn board above; without it (or if it
// cannot be used) the drawn board stays. Measured on that model: its "Flipper" bone carries the deck, the grip lies 3.4 cm
// over it in the middle (4.0 at the edges: concave), the wheels' centres 2.7 cm under it (FlipperSocket: the game's
// Flipper component is that bone's frame, the feet rest 3.8 to 4.2 cm over it). Drawn rigid: the trucks do not tilt.
struct BoardModel {
    std::vector<MeshVertex> verts;   // in the Flipper bone's frame (cm)
    std::vector<uint32_t> idx;
    std::vector<char> wheel;         // per vertex: part of a wheel (to set an old figure's board on its wheels)
    bool ok = false;
};
// a part's colour from the material names of the game's board files
uint32_t BoardPartColour(const std::string& material);
// false + err when the file is not a board model (no SKXX_SkateSkel_Flipper joint)
bool LoadBoardModel(const std::string& bytes, BoardModel& out, std::string& err);
// the model with its Flipper bone at deck (component space); onWheels: lowered or raised onto its lowest wheel (old
// figures without positions); every triangle is given triBone (the deck bone, as the drawn board)
bool PlaceBoardModel(const BoardModel& m, const FTr& deck, bool onWheels, int triBone, Mesh& out);
// the recorded board (BoardPose = the Flipper component, the same frame)
bool PlaceBoardModel(const BoardModel& m, const BoardPose& board, int triBone, Mesh& out);

// 2026-12-10 (owner: "move the feet freely around the board without them going through it; the sole still sets on the
// deck"): the board as a solid for the Studio's foot handles (Studio only: the mod plays the values the handles store).
// In the Flipper's frame: the deck from its bottom (2.2 cm over the Flipper, measured on board.glb) up to the surface the
// feet seat on (kDeckTopOverFlipper), both following the kick (DeckKick), inside the game deck's outline (x -40.1 ..
// +41.3, half width 10.3, rounded ends); under it two boxes round the trucks and wheels (x 17 .. 27 each way, down to
// the wheels' bottom, -5.5). The shoe is tested at 9 points: heel, ball and tip of the sole, both edges under heel and
// ball (pelvis.h half widths), the ankle and the middle of the foot, and the shin (5 balls, kShinRadius). Returns how deep the deepest point is inside (cm, 0:
// none). The sole's points are at the toe bone's level, as the seating measures them.
constexpr float kDeckBottomOverFlipper = 2.2f, kDeckTailEnd = -40.1f, kDeckNoseEnd = 41.3f, kDeckSolidHalfWidth = 10.3f;
constexpr float kTruckZoneIn = 17.f, kTruckZoneOut = 27.f, kWheelBottom = -5.5f;
// the shin as balls of this radius (body.glb's trouser leg: 7.2 to 7.7 cm on average round the shin bone, up to 10)
constexpr float kShinRadius = 7.f;
// grow: every test point counted this much bigger (cm): > 0 says "touching or within grow of it" (BoardFootContact)
// tip false: without the sole's tip point (it follows the foot, not the toe bone: wrong where the toes are bent)
float BoardPenetration(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b, float grow = 0.f, bool tip = true);
// as deep as the collider lets a point be before it stops a foot
constexpr float kBoardTouch = 0.3f;
// 2026-12-11 (review: a foot the GAME has on the deck was never collided, wherever the edited foot was): the same board
// for such a foot, which rests on the deck: its sole counts only once it is under the surface by more than the mod itself
// puts it there. Heel and ball, the sole's middle, which the mod sets on the surface (0.1 cm under at most in 50778
// poses of the handles' mild range): kSeatedSink (the deck is 1.6 cm thick). The edges, which the mod's turn and roll
// take down to 3.1 cm: kSeatedEdgeSink. Not the tip (it does not bend with the toes). The shin as for any foot (never in
// the deck on a seated foot: 0 of 6417 samples of the owner's clips)
constexpr float kSeatedSink = 1.5f, kSeatedEdgeSink = 3.5f;
float BoardSeatedPenetration(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b);
// false: the collider leaves the sole's tip point out for this change of side s's values (from -> to)
bool ColliderTip(const BoardFeet& from, const BoardFeet& to, int s, float seatW, float trust);
// 2026-12-10 (owner: "put a foot on the board, slide it on it, take it off", measured on the pose being EDITED, never
// on the game's foot): the edited sole against the TOP of the deck, the surface the mod seats feet on (board.h:
// kDeckTopOverFlipper + DeckKick along the deck, the sole kSoleOverDeck over it; not board.glb's slightly concave grip,
// so a foot put there in the Studio is where a seated foot would be). Tested on the sole's 7 points of BoardSolidPoints
// (heel, ball, tip, both edges under ball and heel), at the toe bone's level as the seating measures them.
struct SoleTop {
    bool facing = false;   // the sole (its normal toward the knee) within kSoleTopFacingDeg of the deck's up
    int inside = 0;        // sole points inside the deck's outline (BoardPenetration's)
    float gap = 1e9f;      // the lowest of those points over the surface, cm (< 0: under it); 1e9 when none is inside
};
SoleTop SoleOverDeckTop(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b);
// "on the deck's top": facing it, at least two sole points over it, the lowest within kSoleTopTouch of the surface
// (the board collider stops a free foot 0.1-0.8 cm short of it). Estimates, to be set on the owner's clips
constexpr float kSoleTopFacingDeg = 45.f, kSoleTopTouch = 1.f;
inline bool SoleOnDeckTop(const SoleTop& x) { return x.facing && x.inside >= 2 && x.gap > -kSoleTopTouch && x.gap < kSoleTopTouch; }
// the points BoardPenetration tests (component space) and each one's radius (0: a point of the shoe); returns how many
constexpr int kBoardSolidPoints = 14;
int BoardSolidPoints(const FTr* cs, const PelvisRig& r, int s, float out[kBoardSolidPoints][3], float radius[kBoardSolidPoints]);
// 2026-12-10 (owner: "show the collider"): the edges of the solid BoardPenetration tests, as line segments in component
// space (6 floats each: from, to): the deck's outline at its bottom and at the seat surface, joined every few cm, and
// the two truck / wheel boxes
void BoardSolidLines(const BoardPose& b, std::vector<float>& seg);
