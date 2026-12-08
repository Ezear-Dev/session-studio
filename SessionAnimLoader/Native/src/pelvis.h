// P6 lot 2: pelvis offset. The pelvis (and everything it carries) is moved by an offset in component space, but the
// feet stay where they were: each leg is re-solved with a two-bone IK (bone lengths kept, the knee keeps its side,
// the foot keeps its orientation). Shared by the player (in game) and the editor (preview), so both show the same.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "math.h"
#include "board.h"

struct PelvisRig {
    int pelvis = -1;
    int thigh[2] = {-1, -1}, calf[2] = {-1, -1}, foot[2] = {-1, -1};   // [left, right]
    int toe[2] = {-1, -1};         // v0.32: AMXX_L_Toe0 / AMXX_R_Toe0 (heel / tip lift); -1 = none, the lift is skipped
    std::vector<uint8_t> moves;    // 1: moved rigidly with the pelvis (pelvis subtree minus the feet subtrees)
    std::vector<int8_t> footSide;  // 0 / 1: bone in the subtree of that foot (foot included), -1 otherwise
    bool Ok() const { return pelvis >= 0 && thigh[0] >= 0 && thigh[1] >= 0 && calf[0] >= 0 && calf[1] >= 0 && foot[0] >= 0 && foot[1] >= 0; }
};

// by bone names (AMXX_Pelvis, AMXX_L_Thigh...); parents before children. Not Ok() if a bone is missing.
PelvisRig BuildPelvisRig(const std::vector<std::string>& names, const int* parents, int n);
// hip axis (unit, left thigh minus right thigh) of a pose: the axis the regular <-> goofy mirror flips
bool HipAxis(const FTr* cs, const PelvisRig& r, float out[3]);
// offset written for the other body side: its component along the hip axis changes sign
void MirrorOffset(const float axis[3], float v[3]);
// largest s in [0, 1]: the pelvis moved by s * off keeps both feet within reach (ApplyPelvisOffset uses it)
float PelvisReachScale(const FTr* cs, const PelvisRig& r, const float off[3]);
// moves the pelvis by off (shortened to the legs' reach), feet kept. False if nothing was done (rig not Ok, offset ~0).
bool ApplyPelvisOffset(FTr* cs, int n, const PelvisRig& r, const float off[3]);
// 2026-12-06 (clip field "pelvisRot"): the pelvis and everything it carries turn about the pelvis, the feet kept (legs
// re-solved). rot: rotation vector in component space (axis x degrees). Applied after the offset.
bool ApplyPelvisRotation(FTr* cs, int n, const PelvisRig& r, const float rot[3]);
constexpr float kPelvisRotMax = 60.f;
// a rotation vector as a quaternion, and back
Quat RotVecQuat(const float rot[3]);
void QuatRotVec(Quat q, float rot[3]);
// v0.32: each knee turns by kneeDeg[side] degrees about its hip -> ankle line (+ = away from the other leg); the foot
// and its toes do not move at all. Only the thigh and the calf change. False if nothing was done.
bool ApplyKneeOut(FTr* cs, const PelvisRig& r, const float kneeDeg[2]);

// v0.32 "feet on the board" (clip field boardFeet): changes made from the game's own foot, which the game sets on the
// board, so the foot stays on it. The sole is the foot bone's Y-Z plane (its X points up off the sole).
// [0] = left, [1] = right.
struct BoardFeet {
    float knee[2] = {0.f, 0.f};                  // degrees, as ApplyKneeOut
    float slide[2][2] = {{0.f, 0.f}, {0.f, 0.f}};   // cm along the foot's own Y and Z (in the sole's plane)
    float turn[2] = {0.f, 0.f};                  // degrees about the foot's own X (flat on the sole)
    // degrees: + lifts the heel (the foot pivots on the ball, the toes stay flat on the deck: they bend), - lifts the
    // toes (the foot pivots on the heel, the toes come with it)
    float lift[2] = {0.f, 0.f};
    // 2026-12-05 (owner): "Feet snap the board" (on by default): the feet follow the deck (its plane, its kick, kept
    // on it). Off: the changes are made in the foot's own sole plane, nothing holds them on the deck.
    bool snap = true;
    // 2026-12-05: a keyed side (never written; set by EvalBoardFeet): placed on the deck all along, also where its values
    // pass through zero, else the foot jumped onto the deck as soon as a keyed value left zero
    // 2026-12-05 (step 3b): also saved ("on": true) when a foot is attached to the deck with every value at zero
    bool placed[2] = {false, false};
    float roll[2] = {0.f, 0.f};   // degrees about the shoe's length (ankle -> toe): onto an edge, a fine adjustment
    // 1 = the foot is attached to the deck, 0 = free (posed by the leg keys); in between while a keyed clip goes from
    // one to the other
    float on[2] = {1.f, 1.f};
    // 2026-12-08 (owner: never stop the game from holding the feet on the board): cm along the sole's normal (the foot's
    // own X, away from the sole), from where the game put the foot. Used only without a deck ("Feet snap the board" off):
    // the foot keeps following the game's foot, so the board, and may stand off it. A snapped foot ignores it.
    float rise[2] = {0.f, 0.f};
    // 2026-12-08 (owner): each foot is seated on the deck by itself when its sole comes near it (FeetFollowGame kinds;
    // never written, set by EvalBoardFeet). Off: "snap" says it for both feet, as before
    bool autoSeat = false;
    bool Side(int s) const { return on[s] > 1e-3f && (placed[s] || knee[s] != 0.f || slide[s][0] != 0.f || slide[s][1] != 0.f || turn[s] != 0.f || lift[s] != 0.f || roll[s] != 0.f || rise[s] != 0.f); }
    bool Any() const { return Side(0) || Side(1); }
};
// 2026-12-08 (owner, in Studio: dragging a board foot out, the leg stopped with the knee still bent 70-85 deg): the slide
// went up to 30 cm from the game's foot; it now goes as far as the leg reaches (ApplyBoardFeet shortens a slide the leg
// cannot reach). No published mod reads boardFeet yet (it came with v0.32).
constexpr float kKneeOutMax = 60.f, kFootSlideMax = 80.f, kFootTurnMax = 90.f, kHeelLiftMax = 60.f, kTipLiftMax = 40.f, kFootRollMax = 8.f;
constexpr float kFootRiseMin = -10.f, kFootRiseMax = 40.f;   // cm, BoardFeet::rise
// 2026-12-08 (owner: with the snap off the foot could no longer be turned on its length): the roll of a foot NOT seated on
// the deck (no deck: "Feet snap the board" off) may go this far; a seated sole keeps kFootRollMax
constexpr float kFootRollFreeMax = 90.f;
// 2026-12-08: automatic seating. The lowest of heel, ball and tip of the shoe moved in the air: seated in full within
// kSeatFull cm of the deck's surface, free from kSeatNone, blended between
constexpr float kSeatFull = 2.f, kSeatNone = 5.f;
// the deck, for keeping a slid foot on it (the editor's board model: 79.5 x 20.5 cm); the ankle stays this far from
// the deck's ends. A foot the game already put further out may stay there, never go further.
constexpr float kDeckFootHalfLength = 39.75f - 8.f, kDeckFootHalfWidth = 10.25f;
// slide and turn of each foot (its toes with it), the leg re-solved (lengths kept, out of reach the foot stops at the
// reach), then the knee turn. False if nothing was done.
// board (the visible deck in the same space, may be null): the slide stays in the deck's plane and on the deck, the
// turn is about the deck's up. Without it (another player's skater), the foot's own sole plane is used.
// 2026-12-05 diagnostic: where each foot ended (deck frame, cm: x along the deck + toward the nose, y across; gap over the
// deck model's surface), and the share of its slide kept (1 = all, less when the leg could not reach)
struct FeetProbe {
    bool on[2] = {false, false};
    float k[2] = {1.f, 1.f};
    float heelX[2] = {}, heelGap[2] = {}, ballX[2] = {}, ballGap[2] = {}, tipX[2] = {}, tipY[2] = {}, tipGap[2] = {};
    // 2026-12-08: the GAME's leg as it came in, before the reference offsets were put back (Player::PostApply): how far
    // the ankle sat off the shin bone's axis (deg) and from its reference length (cm, + = stretched); the knee the same
    // against the thigh bone
    float shinOff[2] = {}, shinLen[2] = {}, thighOff[2] = {}, thighLen[2] = {};
};
// the sideways tilt of a snapped sole. Kept (the player and the editor, 2026-12-05, owner: "keep the foot's orientation
// the clip gives; the deck surface describes the measured deck, it does not lay the shoe flat"): the pose's own tilt
// (the game's, with the clip's turn and lift), turned only by the nose / tail's change of slope where the foot moved;
// heel, ball and tip are then set onto the deck's surface (board.h). FlatOnDeck: laid flat on the deck's local surface
// (offline comparison only).
enum class SoleTilt { Kept, FlatOnDeck };
// how much lower than the heel and the ball the shoe's tip point (kShoeTipAhead past the toe bone, at its level) is set,
// so that the shoe's front end touches the deck the ball's sole touches: the shoe's shape, not a gap. Measured on the
// character model (body.glb, bind pose, both shoes, 2026-12-05), heights of the sole's underside along the sole normal
// from the toe bone: heel -0.40, under the ankle -0.3, ball -0.11, then the toe cap rises: +0.02 at 3 cm, +0.29 at 6,
// +0.51 at 8, +0.70 at the front end (9.4 cm). 0.70 + 0.11: the front end on the deck (2026-12-05, owner: the tips stood
// a little over the deck in game with 0.6, which left the front end about 0.24 cm up). A rigid toe can not lay that
// curved cap down everywhere: the middle of the cap (4 to 6 cm) then goes about 0.14 cm under the ball's level.
constexpr float kTipSoleRise = 0.81f;
// 2026-12-05 (owner, in game and in replay, BS Boardslide: with the heel up the shoe's tip stood visibly off the deck
// while the flat sole touched it, even with the surface 0.3 cm lower): with the heel up only, the tip point is set this
// much lower again, reached over the first 7 deg of lift (no jump when a lift starts). Seen in game, not measured: the
// game's shoe may not be body.glb's. The flat foot does not use it.
constexpr float kTipHeelUpDrop = 0.5f, kTipDropFullLift = 7.f;
inline float TipHeelUpDrop(float lift) { return lift <= 0.f ? 0.f : lift >= kTipDropFullLift ? kTipHeelUpDrop : kTipHeelUpDrop * lift / kTipDropFullLift; }
// 2026-12-08: the gap of foot s's sole over the deck (SeatWeight: 1 seated .. 0 free)
float SoleGapOverDeck(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b);
float SeatWeight(float gap);
bool ApplyBoardFeet(FTr* cs, int n, const PelvisRig& r, const BoardFeet& f, const BoardPose* board = nullptr,
                    FeetProbe* probe = nullptr, SoleTilt tilt = SoleTilt::Kept);
// the same changes written for the other body side (a mirrored clip): measured on this pose, through the hip plane
BoardFeet MirrorBoardFeet(const FTr* cs, const PelvisRig& r, const BoardFeet& f);
// for the editor's handles, on the pose WITHOUT the change of that side: the knee turn that points the knee toward
// target (NaN if none), the slide that brings the ankle nearest target, the turn that matches the foot rotation footQ
float KneeOutToward(const FTr* cs, const PelvisRig& r, int side, const float target[3]);
void FootSlideToward(const FTr* cs, const PelvisRig& r, int side, const float target[3], float out[2], const BoardPose* board = nullptr);
float FootTurnOf(const FTr* cs, const PelvisRig& r, int side, Quat footQ, const BoardPose* board = nullptr);
// the axis a foot turns about (the deck's up, toward the foot's sole up) and the up its heel / tip lift is measured
// along (the deck's up, else the foot's X toward its knee), as ApplyBoardFeet uses them
void FootTurnAxis(const FTr* cs, const PelvisRig& r, int side, const BoardPose* board, float out[3]);
void FootLiftUp(const FTr* cs, const PelvisRig& r, int side, const BoardPose* board, float out[3]);
// the turn AND the heel / tip lift that match the foot rotation footQ (on the pose without both for that side)
void FootTurnLiftOf(const FTr* cs, const PelvisRig& r, int side, Quat footQ, const BoardPose* board, float& turn, float& lift);
