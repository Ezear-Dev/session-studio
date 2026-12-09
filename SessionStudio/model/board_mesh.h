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
