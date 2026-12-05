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
    bool Side(int s) const { return knee[s] != 0.f || slide[s][0] != 0.f || slide[s][1] != 0.f || turn[s] != 0.f || lift[s] != 0.f; }
    bool Any() const { return Side(0) || Side(1); }
};
constexpr float kKneeOutMax = 60.f, kFootSlideMax = 30.f, kFootTurnMax = 90.f, kHeelLiftMax = 60.f, kTipLiftMax = 40.f;
// the deck, for keeping a slid foot on it (the editor's board model: 79.5 x 20.5 cm); the ankle stays this far from
// the deck's ends. A foot the game already put further out may stay there, never go further.
constexpr float kDeckFootHalfLength = 39.75f - 8.f, kDeckFootHalfWidth = 10.25f;
// slide and turn of each foot (its toes with it), the leg re-solved (lengths kept, out of reach the foot stops at the
// reach), then the knee turn. False if nothing was done.
// board (the visible deck in the same space, may be null): the slide stays in the deck's plane and on the deck, the
// turn is about the deck's up. Without it (another player's skater), the foot's own sole plane is used.
bool ApplyBoardFeet(FTr* cs, int n, const PelvisRig& r, const BoardFeet& f, const BoardPose* board = nullptr);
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
