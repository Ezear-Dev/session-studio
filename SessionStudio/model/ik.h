// Session Studio -- analytic "two bone" IK (arm -> forearm -> hand), in UE component space.
// Method: always start from the BASE pose of the gesture;
//   1) the forearm bends around its hinge (arm x forearm axis) to the angle given by the law of cosines;
//   2) the whole chain swings by the shortest arc towards the target;
//   3) elbowDeltaDeg turns the elbow around the shoulder -> target axis (relative to the gesture).
// So the forearm only moves as a hinge, without twist, and no fixed reference can flip.
#pragma once
#include "../../SessionAnimLoader/Native/src/math.h"

// shortest rotation that brings direction a onto direction b (any non-zero vectors)
Quat ShortestArc(const float a[3], const float b[3]);
// rotation of angle deg around the (unit) axis
Quat AxisAngleDeg(const float axis[3], float deg);

// New rotations IN COMPONENT SPACE. upper/fore/hand: base pose of the gesture. The target is clamped to the reach.
// keepHandWorld: the hand keeps its orientation, else it follows the forearm.
// elbow delta (degrees, around the upper -> end axis) that brings the elbow (fore) closest to the target;
// NaN if degenerate (straight arm, or target on the axis). Same direction as elbowDeltaDeg of SolveTwoBoneIK.
float SwivelToward(const FTr& upper, const FTr& fore, const FTr& end, const float target[3]);
// rotation IN COMPONENT SPACE of bone, by the shortest arc, that points bone -> child at the target; false if degenerate
bool AimBone(const FTr& bone, const FTr& child, const float target[3], Quat& outBone);

// 2026-12-07: the turn, in degrees (-180..180), that the rotation q makes about the unit axis (the part of q that is a turn
// about it). q and -q are the same rotation: the sign is fixed first, else a q with a negative w gave about +-360 deg
// (owner: the foot ring flung the foot to its limit)
float TwistAboutDeg(Quat q, const float axis[3]);

// "Lock knee" (2026-12-07): the knee (fore) does not move; only the shin turns about it, so the ankle goes to the point
// nearest the target on the ball of radius = shin length around the knee. The knee stays a hinge: the thigh turns
// about its own length (the knee does not move) at most kLockTwistMax, the leg bends between kLockBendMin and
// kLockBendMax and never backwards. reached = where the ankle goes. false if the leg is degenerate.
// 2026-12-08 (owner: "the knee turns over" with Lock knee; measured on BS Tail: the knee turned up to 49 deg for a 30 cm
// pull): the thigh's turn about its own length is now kept to 20 deg (was 60)
constexpr float kLockTwistMax = 20.f, kLockBendMin = 5.f, kLockBendMax = 150.f;
bool SolveLockedKnee(const FTr& upper, const FTr& fore, const FTr& end, const float target[3], bool keepEndWorld,
                     Quat& outUpper, Quat& outFore, Quat& outEnd, float reached[3]);

bool SolveTwoBoneIK(const FTr& upper, const FTr& fore, const FTr& hand, const float target[3], float elbowDeltaDeg,
                    bool keepHandWorld, Quat& outUpper, Quat& outFore, Quat& outHand);
// 2026-12-08: the most a knee / an elbow turns about the hip -> ankle (shoulder -> hand) line when it is pulled with the
// foot / hand kept in place (was unlimited: a knee pulled across that line went round by up to 123 deg)
constexpr float kKneeSwivelMax = 45.f, kElbowSwivelMax = 90.f;
