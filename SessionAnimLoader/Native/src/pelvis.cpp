#include "pelvis.h"
#include <cmath>
#include <vector>

namespace {
float Len3(const float v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
Quat ArcQ(const float a[3], const float b[3]) {   // shortest rotation taking direction a to direction b
    const float la = Len3(a), lb = Len3(b);
    if (la < 1e-6f || lb < 1e-6f) return QIdent;
    const float ax = a[0] / la, ay = a[1] / la, az = a[2] / la, bx = b[0] / lb, by = b[1] / lb, bz = b[2] / lb;
    const float d = ax * bx + ay * by + az * bz;
    if (d < -0.99999f) {
        float px = -ay, py = ax, pz = 0.f;
        if (std::fabs(az) > 0.9f) { px = 0.f; py = -az; pz = ay; }
        const float lp = std::sqrt(px * px + py * py + pz * pz);
        return Quat{px / lp, py / lp, pz / lp, 0.f};
    }
    return QNorm(Quat{ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx, 1.f + d});
}
void SetQ(FTr& t, Quat q) { t.qx = q.x; t.qy = q.y; t.qz = q.z; t.qw = q.w; }
float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Quat AxisAngle(const float axis[3], float deg) {
    const float l = Len3(axis);
    if (l < 1e-6f) return QIdent;
    const float h = 0.5f * deg * 0.01745329252f, s = std::sin(h) / l;
    return QNorm(Quat{axis[0] * s, axis[1] * s, axis[2] * s, std::cos(h)});
}
void Axis(Quat q, int i, float out[3]) { out[0] = i == 0; out[1] = i == 1; out[2] = i == 2; QRotVec(q, out[0], out[1], out[2]); }
// the axis a foot turns about: the deck's up when the deck is known (on the foot's side of it), else the foot's X
void TurnAxis(Quat footQ, const BoardPose* board, float out[3]) {
    Axis(footQ, 0, out);
    if (!board) return;
    float up[3];
    Axis(board->q, 2, up);
    const float s = Dot3(up, out) < 0.f ? -1.f : 1.f;
    for (int k = 0; k < 3; k++) out[k] = up[k] * s;
}
// the slide vector of a foot: along its own Y and Z, then flattened onto the deck's plane when the deck is known
void SlideVector(Quat footQ, const BoardPose* board, float s0, float s1, float v[3]) {
    float ay[3], az[3];
    Axis(footQ, 1, ay); Axis(footQ, 2, az);
    for (int k = 0; k < 3; k++) v[k] = ay[k] * s0 + az[k] * s1;
    if (!board) return;
    float up[3];
    Axis(board->q, 2, up);
    const float d = Dot3(v, up);
    for (int k = 0; k < 3; k++) v[k] -= d * up[k];
}
// the shoe's tip past the toe bone: 9.4 cm, measured on the character model (body.glb, bind pose, both feet,
// 2026-12-05); the toe cap is skinned to the toe bone (weight 0.9) and the sole is at the toe bone's level (0.4 cm
// under it). Other shoes in the game were not measured.
constexpr float kShoeTipAhead = 9.4f;
// 2026-12-05 (owner: the heel did not go far enough across): a flat foot is held on the deck by the middle of its sole,
// 7 cm behind the ball (heel to ball: about 13 cm in the BS Smith recording), so the toes may hang over the edge
constexpr float kFlatFootHold = 7.f;
// the deck's surface over the Flipper: board.h (kDeckTopOverFlipper, DeckKick). 2026-12-05 (owner: "Feet snap the
// board" is a contact, no vertical offset): the snapped sole touches it; the toe cap: kTipSoleRise (pelvis.h). Before: 1.6
// cm over a deck top set 1.7 cm too low, then the game's own ball height clamped to 0..0.3 cm over it (the soles went
// about 1.5 cm into the deck in game, BS Smith).
// 2026-12-05 (owner: the contact point must not move while the heel rises): the shoe's tip, the ONE point the sole
// stands on when the heel is up. A point of the toe bone (out, in its frame): kShoeTipAhead past it, along the foot's
// forward flat on "up" (the deck's up, or the foot's X toward the knee). Taken once per placement, after the slide and
// turn; the snap, the deck outline, the heel lift and the probe all use this same point. False without a toe bone.
bool ShoeTipAnchor(const FTr* cs, const PelvisRig& r, int s, const float up[3], float out[3]) {
    if (r.toe[s] < 0) return false;
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]];
    float fw[3] = {T.px - F.px, T.py - F.py, T.pz - F.pz};
    const float fu = Dot3(fw, up);
    for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
    const float l = Len3(fw);
    if (l < 1.f) return false;
    for (int k = 0; k < 3; k++) out[k] = fw[k] / l * kShoeTipAhead;
    QRotVec(QInv(TrQ(T)), out[0], out[1], out[2]);
    return true;
}
// the anchor (ShoeTipAnchor) where it is now
void AnchorAt(const FTr* cs, const PelvisRig& r, int s, const float anchor[3], float out[3]) {
    const FTr& T = cs[r.toe[s]];
    float p[3] = {anchor[0], anchor[1], anchor[2]};
    QRotVec(TrQ(T), p[0], p[1], p[2]);
    out[0] = T.px + p[0]; out[1] = T.py + p[1]; out[2] = T.pz + p[2];
}
// 2026-12-10 (owner: in Studio a toe tip snapped 16 deg back and forth, HeelFlip_RGS_regular_4 at 0.164 s): rolled near 90
// deg (a clip's roll), the sole stands square to the shin and "toward the knee" chose its side at random from one instant to
// the next: the heel / toe lift (8 deg) went one way then the other. While a foot is placed (ApplyBoardFeetImpl) the side is
// the one the GAME's foot had before our changes (it never rolls a foot that far): tSoleSign, -1 / +1 along the foot's X
static thread_local float tSoleSign = 0.f;
struct SoleSignScope {
    explicit SoleSignScope(float s) { tSoleSign = s; }
    ~SoleSignScope() { tSoleSign = 0.f; }
};
// the normal of a shoe's sole: the foot's X (F), turned toward its knee (K, the calf)
void SoleNormal(const FTr& F, const FTr& K, float sN[3]) {
    Axis(TrQ(F), 0, sN);
    if (tSoleSign != 0.f) {
        if (tSoleSign < 0.f) for (int i = 0; i < 3; i++) sN[i] = -sN[i];
        return;
    }
    const float k[3] = {K.px - F.px, K.py - F.py, K.pz - F.pz};
    if (Dot3(sN, k) < 0.f) for (int i = 0; i < 3; i++) sN[i] = -sN[i];
}
// the "up" of foot s for the anchor and the lift: the deck's up, or its sole's normal
void FootUp(const FTr* cs, const PelvisRig& r, int s, const BoardPose* board, float up[3]) {
    if (board) { Axis(board->q, 2, up); return; }
    SoleNormal(cs[r.foot[s]], cs[r.calf[s]], up);
}
// 2026-12-05 (owner: in the Studio the back foot slid off the tail kept the tail's lean): the middle of a foot's sole,
// kFlatFootHold behind the ball along the sole itself (F the foot, T its toe, K its calf). Taken along the ankle -> ball
// line flattened on the deck instead, a foot leaning 18 deg on the tail put it 1.5 cm toward the middle (the ankle is
// not over the sole there), so the slope of its spot was read too small (14 deg instead of 18).
void SoleMid(const FTr& F, const FTr& T, const FTr& K, float m[3]) {
    float sN[3];
    SoleNormal(F, K, sN);
    const float h = (F.px - T.px) * sN[0] + (F.py - T.py) * sN[1] + (F.pz - T.pz) * sN[2];
    const float fw[3] = {T.px - (F.px - sN[0] * h), T.py - (F.py - sN[1] * h), T.pz - (F.pz - sN[2] * h)};
    const float l = Len3(fw);
    for (int i = 0; i < 3; i++) m[i] = (&T.px)[i] - (l > 1e-3f ? fw[i] / l * kFlatFootHold : 0.f);
}
// heel (+) or tip (-) lift of foot s, after its slide and turn; Fn = the ankle, moved with it. Up = the deck's up, or
// the sole's normal. Heel: the toes and foot turn about the shoe's tip (anchor: ShoeTipAnchor, it does not move; null:
// kShoeTipAhead past the ball), then the foot alone about the ball (see below). Tip: the foot and toes pivot on the heel
// (under the ankle, at the ball's level).
// how far the toes tilt with a heel lift (turning about the shoe's tip), the rest bends the foot at the ball: the whole
// lift up to kToeCapTilt (the toe cap's own front curve: the shoe rolls onto it at once), then a quarter of the lift if
// that is more
constexpr float kToeLiftShare = 0.25f, kToeCapTilt = 7.f;
void LiftFoot(FTr* cs, int n, const PelvisRig& r, int s, float lift, const BoardPose* board, float Fn[3], const float* anchor = nullptr, bool rigid = false) {
    if (rigid) {   // 2026-12-08 (owner): a foot in the air does not bend its toes: the whole shoe turns about the ankle
        float sN[3], v[3] = {cs[r.toe[s]].px - cs[r.foot[s]].px, cs[r.toe[s]].py - cs[r.foot[s]].py, cs[r.toe[s]].pz - cs[r.foot[s]].pz};
        SoleNormal(cs[r.foot[s]], cs[r.calf[s]], sN);
        float L[3] = {sN[1] * v[2] - sN[2] * v[1], sN[2] * v[0] - sN[0] * v[2], sN[0] * v[1] - sN[1] * v[0]};   // + : the toes go down
        const float l = Len3(L);
        if (l < 1e-3f) return;
        for (float& x : L) x /= l;
        const Quat q = AxisAngle(L, lift);
        const float A[3] = {cs[r.foot[s]].px, cs[r.foot[s]].py, cs[r.foot[s]].pz};
        for (int i = 0; i < n; i++) {
            if (r.footSide[i] != s) continue;
            float p[3] = {cs[i].px - A[0], cs[i].py - A[1], cs[i].pz - A[2]};
            QRotVec(q, p[0], p[1], p[2]);
            cs[i].px = A[0] + p[0]; cs[i].py = A[1] + p[1]; cs[i].pz = A[2] + p[2];
            SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
        }
        Fn[0] = A[0]; Fn[1] = A[1]; Fn[2] = A[2];
        return;
    }
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]];
    const float A[3] = {F.px, F.py, F.pz}, B[3] = {T.px, T.py, T.pz};
    float up[3];
    FootUp(cs, r, s, board, up);
    float fwd[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]};
    const float fu = Dot3(fwd, up);
    for (int k = 0; k < 3; k++) fwd[k] -= fu * up[k];
    const float lf = Len3(fwd);
    if (lf < 1e-3f) return;
    for (float& x : fwd) x /= lf;
    float L[3] = {up[1] * fwd[2] - up[2] * fwd[1], up[2] * fwd[0] - up[0] * fwd[2], up[0] * fwd[1] - up[1] * fwd[0]};
    if (board) {   // 2026-12-05: about the shoe's own side axis (sole normal x forward), set on the local surface by the
        // snap: the heel rises square to the nose / tail's slope, and the sideways tilt stays (the pivot is unchanged)
        // with the ankle -> ball vector itself, not the forward flat on the deck: on a kick the sole is tilted against the
        // deck's up, and that flat forward put the axis up to 12 deg off the sole (the shoe rolled sideways as the heel rose)
        float sN[3];
        FootUp(cs, r, s, nullptr, sN);
        const float v[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]};
        const float c[3] = {sN[1] * v[2] - sN[2] * v[1], sN[2] * v[0] - sN[0] * v[2], sN[0] * v[1] - sN[1] * v[0]};
        const float lc = Len3(c);
        if (lc > 0.2f * Len3(v)) for (int k = 0; k < 3; k++) L[k] = c[k] / lc;
    }
    // + about up x fwd: the toes go down, i.e. the heel up
    auto turnAbout = [&](const float P[3], float deg, bool toes) {   // the foot (and its toes) about P
        const Quat q = AxisAngle(L, deg);
        for (int i = 0; i < n; i++) {
            if (r.footSide[i] != s || (!toes && i != r.foot[s])) continue;
            float p[3] = {cs[i].px - P[0], cs[i].py - P[1], cs[i].pz - P[2]};
            QRotVec(q, p[0], p[1], p[2]);
            cs[i].px = P[0] + p[0]; cs[i].py = P[1] + p[1]; cs[i].pz = P[2] + p[2];
            SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
        }
    };
    if (lift > 0.f) {
        // the toes and foot turn kToeLiftShare of the lift about the shoe's tip (the anchor: it does not move), then the
        // foot alone the rest about the ball (the toe bone's origin). 2026-12-05, owner, in turn: with half the shoe stood on
        // its front end (a wedge of air under the toe cap); with none (the toes kept flat) it bent at the ball, the
        // metatarsals on the deck and the toes looking raised ("the pivot is too far from the tip"). A quarter: at 30 deg
        // the toe cap tilts 7.5 deg, about its own front curve (body.glb: 0.29 cm at 6 cm to 0.70 at 9.4 past the toe
        // bone, 7 deg), so the shoe stands on its last 3 cm or so. 2026-12-05 (owner: right for a 41 deg lift, the pivot
        // still wrong on the other foot, lifted 13 deg: a quarter, 3.25 deg, bent it at the ball again): the toes take the
        // whole lift up to kToeCapTilt, so a shoe rolls onto its toe cap's front as soon as its heel leaves the deck.
        const float toeTilt = std::fmax(kToeLiftShare * lift, std::fmin(lift, kToeCapTilt));
        float T[3];
        if (anchor) AnchorAt(cs, r, s, anchor, T);
        else for (int k = 0; k < 3; k++) T[k] = B[k] + fwd[k] * kShoeTipAhead;
        turnAbout(T, toeTilt, true);
        const float B2[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
        turnAbout(B2, lift - toeTilt, false);
    } else {   // toes up: the whole shoe about the heel, under the ankle at the sole's level
        const float h = Dot3(A, up) - Dot3(B, up);
        float H[3];
        for (int k = 0; k < 3; k++) H[k] = A[k] - up[k] * h;
        turnAbout(H, lift, true);
    }
    Fn[0] = cs[r.foot[s]].px; Fn[1] = cs[r.foot[s]].py; Fn[2] = cs[r.foot[s]].pz;
}
// 2026-12-05 (owner: the sole no longer followed the nose / tail, and the tip must too): "Feet snap the board". The
// heel (under the ankle), the ball (the toe bone) and the tip (kShoeTipAhead past it) are set onto (in contact with) the deck's
// surface, nose and tail kick included: the shoe rises with the heel's spot, pitches about the heel for the ball, and the
// toes bend about the ball for the tip. (Before, each point kept the game's own gap: on BS Smith the game's right tip
// was 1.3 cm inside the tail, and it stayed so.) anchor: the tip (ShoeTipAnchor, in the toe's frame); mid0: the middle
// of the sole before this move (SoleMid), the slope there is the one the foot lies on; Fn = the ankle, moved with it;
// heelOut: the heel point used, in the foot's frame.
void ConformFoot(FTr* cs, int n, const PelvisRig& r, int s, const BoardPose& b, const float anchor[3], const float mid0[3],
                 float Fn[3], float heelOut[3], bool flatOnDeck) {
    if (r.toe[s] < 0) return;
    float dx[3], dy[3], up[3];
    Axis(b.q, 0, dx); Axis(b.q, 1, dy); Axis(b.q, 2, up);
    // the shoe's heel and tip, as points of its bones (taken before the roll below). 2026-12-05: on the sole's own plane
    // (its normal: the foot's X toward the knee), no longer flat on the deck: the game's sole is not parallel to the
    // Flipper's up in grinds (foot X . board up 0.95 to 1.0), so these must be points of the sole
    float sole[3];
    FootUp(cs, r, s, nullptr, sole);
    const FTr& F = cs[r.foot[s]];
    const float A[3] = {F.px, F.py, F.pz}, B[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
    const float h = (A[0] - B[0]) * sole[0] + (A[1] - B[1]) * sole[1] + (A[2] - B[2]) * sole[2];
    float H[3], fwd[3];
    for (int k = 0; k < 3; k++) { H[k] = A[k] - sole[k] * h; fwd[k] = B[k] - H[k]; }
    const float fu = Dot3(fwd, sole);
    for (int k = 0; k < 3; k++) fwd[k] -= fu * sole[k];
    const float lHB = Len3(fwd);
    if (lHB < 1.f) return;
    for (int k = 0; k < 3; k++) fwd[k] /= lHB;
    const float* tipL = anchor;   // the tip, in the toe's frame (the placement's one anchor)
    float heelL[3] = {H[0] - A[0], H[1] - A[1], H[2] - A[2]};   // the heel, in the foot's frame
    QRotVec(QInv(TrQ(F)), heelL[0], heelL[1], heelL[2]);
    // 0) the sideways tilt (SoleTilt, pelvis.h).
    // FlatOnDeck (offline comparison only), 2026-12-05 (owner, twice: the shoe did not follow the nose / tail enough). It is set
    // ABSOLUTELY to the deck's local surface at the middle of the sole: the shoe turns about its own forward until its
    // sole normal (the foot's X, toward the knee) lies in the plane of that forward and the surface's normal there
    // (up - DeckKickSlope(x) dx: the grip the Studio draws). Before, only the change of slope since the game's spot was
    // applied, so the game's own tilt against the Flipper (foot X . board up 0.95 to 1.0 in grinds) stayed: up to 47 deg
    // sideways in the offline test. The pitch along the shoe is then set by the heights below (heel, ball, tip).
    // Kept (the player and the editor, 2026-12-05, owner: keep the foot's orientation the clip gives): only the change of
    // slope since the game's spot (mid0) is applied, below. (The BS Smith soles that went through the deck in game came
    // from the deck's height, 1.7 cm too low before board.h's kDeckTopOverFlipper, not from the tilt.)
    if (!flatOnDeck) {
        // the shoe turns with the deck's surface, about the deck's Y (the kick's own axis), by the change of slope between
        // the game's spot (the middle of its sole) and the new one (the rule committed in 93f951a)
        // mid0: the game's spot (SoleMid of the pose before this move); the new one: SoleMid of the foot now
        const float* m0 = mid0;
        float m1[3];
        SoleMid(cs[r.foot[s]], cs[r.toe[s]], cs[r.calf[s]], m1);
        const float x0 = (m0[0] - b.p[0]) * dx[0] + (m0[1] - b.p[1]) * dx[1] + (m0[2] - b.p[2]) * dx[2];
        const float x1 = (m1[0] - b.p[0]) * dx[0] + (m1[1] - b.p[1]) * dx[1] + (m1[2] - b.p[2]) * dx[2];
        const float d = (std::atan(DeckKickSlope(x1)) - std::atan(DeckKickSlope(x0))) * 57.29578f;
        if (std::fabs(d) > 1e-3f) {
            const Quat q = AxisAngle(dy, -d);   // about the deck's Y, - tilts the deck's X up: a rising nose
            for (int i = 0; i < n; i++) {
                if (r.footSide[i] != s) continue;
                float p[3] = {cs[i].px - m1[0], cs[i].py - m1[1], cs[i].pz - m1[2]};
                QRotVec(q, p[0], p[1], p[2]);
                cs[i].px = m1[0] + p[0]; cs[i].py = m1[1] + p[1]; cs[i].pz = m1[2] + p[2];
                SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
            }
        }
    } else {
        float sN[3];
        SoleNormal(F, cs[r.calf[s]], sN);
        float f[3] = {cs[r.toe[s]].px - F.px, cs[r.toe[s]].py - F.py, cs[r.toe[s]].pz - F.pz};   // the shoe's forward
        const float fs = Dot3(f, sN);
        for (int k = 0; k < 3; k++) f[k] -= fs * sN[k];
        const float lf = Len3(f);
        if (lf > 1e-3f) {
            for (float& x : f) x /= lf;
            float m[3];   // the middle of the sole
            for (int k = 0; k < 3; k++) m[k] = (&cs[r.toe[s]].px)[k] - f[k] * kFlatFootHold;
            const float xm = (m[0] - b.p[0]) * dx[0] + (m[1] - b.p[1]) * dx[1] + (m[2] - b.p[2]) * dx[2];
            const float sl = DeckKickSlope(xm);
            float nn[3] = {up[0] - sl * dx[0], up[1] - sl * dx[1], up[2] - sl * dx[2]};
            const float nf = Dot3(nn, f);
            for (int k = 0; k < 3; k++) nn[k] -= nf * f[k];   // seen along the shoe's forward
            const float ln = Len3(nn);
            if (ln > 1e-3f) {
                for (float& x : nn) x /= ln;
                const float c[3] = {sN[1] * nn[2] - sN[2] * nn[1], sN[2] * nn[0] - sN[0] * nn[2], sN[0] * nn[1] - sN[1] * nn[0]};
                const float d = std::atan2(Dot3(c, f), Dot3(sN, nn)) * 57.29578f;
                if (std::fabs(d) > 1e-3f) {
                    const Quat q = AxisAngle(f, d);
                    for (int i = 0; i < n; i++) {
                        if (r.footSide[i] != s) continue;
                        float p[3] = {cs[i].px - m[0], cs[i].py - m[1], cs[i].pz - m[2]};
                        QRotVec(q, p[0], p[1], p[2]);
                        cs[i].px = m[0] + p[0]; cs[i].py = m[1] + p[1]; cs[i].pz = m[2] + p[2];
                        SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
                    }
                }
            }
        }
    }
    auto gap = [&](const float p[3]) {   // over the deck's surface (its top: kDeckTopOverFlipper over the Flipper, + kick)
        const float x = (p[0] - b.p[0]) * dx[0] + (p[1] - b.p[1]) * dx[1] + (p[2] - b.p[2]) * dx[2];
        const float z = (p[0] - b.p[0]) * up[0] + (p[1] - b.p[1]) * up[1] + (p[2] - b.p[2]) * up[2];
        return z - kDeckTopOverFlipper - kSoleOverDeck - DeckKick(x);   // the soles kSoleOverDeck over it (board.h)
    };
    {   // after the roll: the heel where the foot took it, the forward flat on the deck again
        float p[3] = {heelL[0], heelL[1], heelL[2]};
        QRotVec(TrQ(F), p[0], p[1], p[2]);
        for (int k = 0; k < 3; k++) { H[k] = F.px * (k == 0) + F.py * (k == 1) + F.pz * (k == 2) + p[k]; fwd[k] = (&cs[r.toe[s]].px)[k] - H[k]; }
        const float fu2 = Dot3(fwd, up);
        for (int k = 0; k < 3; k++) fwd[k] -= fu2 * up[k];
        const float l2 = Len3(fwd);
        if (l2 > 1e-3f) for (int k = 0; k < 3; k++) fwd[k] /= l2;
    }
    // 2026-12-05: the pitch (and the toes' bend) turn about the shoe's own side axis (its sole normal x its forward), so
    // they keep the sideways tilt set above (about the deck's plane they undid part of it on a kick)
    float L[3] = {up[1] * fwd[2] - up[2] * fwd[1], up[2] * fwd[0] - up[0] * fwd[2], up[0] * fwd[1] - up[1] * fwd[0]};
    {
        float sN[3];
        SoleNormal(F, cs[r.calf[s]], sN);
        // Kept (the sole keeps its own sideways tilt, so it is not flat on the deck): the heel -> ball vector on the sole
        // itself, else the pitch changed that tilt (up to 4 deg in the offline test). FlatOnDeck: the forward flat on the
        // deck, measured slightly better there (0.49 deg against 0.73)
        float v[3] = {fwd[0], fwd[1], fwd[2]};
        if (!flatOnDeck) for (int k = 0; k < 3; k++) v[k] = (&cs[r.toe[s]].px)[k] - H[k];
        const float c[3] = {sN[1] * v[2] - sN[2] * v[1], sN[2] * v[0] - sN[0] * v[2], sN[0] * v[1] - sN[1] * v[0]};
        const float lc = Len3(c);
        if (lc > 0.2f * Len3(v)) for (int k = 0; k < 3; k++) L[k] = c[k] / lc;
    }
    auto turnAbout = [&](const float P[3], float deg, bool toesOnly) {   // + about L: the toes go down
        const Quat q = AxisAngle(L, deg);
        for (int i = 0; i < n; i++) {
            if (r.footSide[i] != s || (toesOnly && i != r.toe[s])) continue;
            float p[3] = {cs[i].px - P[0], cs[i].py - P[1], cs[i].pz - P[2]};
            QRotVec(q, p[0], p[1], p[2]);
            cs[i].px = P[0] + p[0]; cs[i].py = P[1] + p[1]; cs[i].pz = P[2] + p[2];
            SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
        }
    };
    auto at = [&](int bone, const float loc[3], float out[3]) {
        float p[3] = {loc[0], loc[1], loc[2]};
        QRotVec(TrQ(cs[bone]), p[0], p[1], p[2]);
        out[0] = cs[bone].px + p[0]; out[1] = cs[bone].py + p[1]; out[2] = cs[bone].pz + p[2];
    };
    // 1) the whole shoe up or down: the heel onto the deck
    const float dH = -gap(H);
    for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += up[0] * dH; cs[i].py += up[1] * dH; cs[i].pz += up[2] * dH; }
    // 2) pitched about the heel: the ball onto the deck (a few steps: its spot along a kick moves a little as it turns)
    for (int it = 0; it < 4; it++) {
        float Hn[3], Bn[3];
        at(r.foot[s], heelL, Hn);
        for (int k = 0; k < 3; k++) Bn[k] = (&cs[r.toe[s]].px)[k];
        const float e = -gap(Bn);
        if (std::fabs(e) < 1e-3f) break;
        const float v[3] = {L[1] * (Bn[2] - Hn[2]) - L[2] * (Bn[1] - Hn[1]),
                            L[2] * (Bn[0] - Hn[0]) - L[0] * (Bn[2] - Hn[2]),
                            L[0] * (Bn[1] - Hn[1]) - L[1] * (Bn[0] - Hn[0])};
        const float x = (Bn[0] - b.p[0]) * dx[0] + (Bn[1] - b.p[1]) * dx[1] + (Bn[2] - b.p[2]) * dx[2];
        const float dg = Dot3(v, up) - DeckKickSlope(x) * Dot3(v, dx);
        if (std::fabs(dg) < 1e-3f) break;
        float rad = e / dg;
        if (rad > 0.5f) rad = 0.5f;
        if (rad < -0.5f) rad = -0.5f;
        turnAbout(Hn, rad * 57.29578f, false);
    }
    // 3) the toes bent about the ball: the tip kTipSoleRise under the deck's surface (the toe cap's curve; steps as above)
    for (int it = 0; it < 4; it++) {
        float Tn[3];
        at(r.toe[s], tipL, Tn);
        const float e = -kTipSoleRise - gap(Tn);
        if (std::fabs(e) < 1e-3f) break;
        const float Bn[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
        const float v[3] = {L[1] * (Tn[2] - Bn[2]) - L[2] * (Tn[1] - Bn[1]),
                            L[2] * (Tn[0] - Bn[0]) - L[0] * (Tn[2] - Bn[2]),
                            L[0] * (Tn[1] - Bn[1]) - L[1] * (Tn[0] - Bn[0])};
        const float x = (Tn[0] - b.p[0]) * dx[0] + (Tn[1] - b.p[1]) * dx[1] + (Tn[2] - b.p[2]) * dx[2];
        const float dg = Dot3(v, up) - DeckKickSlope(x) * Dot3(v, dx);
        if (std::fabs(dg) < 1e-3f) break;
        float rad = e / dg;
        if (rad > 0.5f) rad = 0.5f;
        if (rad < -0.5f) rad = -0.5f;
        turnAbout(Bn, rad * 57.29578f, true);
    }
    Fn[0] = cs[r.foot[s]].px; Fn[1] = cs[r.foot[s]].py; Fn[2] = cs[r.foot[s]].pz;
    for (int k = 0; k < 3; k++) heelOut[k] = heelL[k];
}
// keeps the slid ankle Fn on the deck (from0 = the game's ankle: never pushed further in than where the game had it)
// 2026-12-05 (owner: on BS Smith the lifted heel's tip could be pulled right off the board): with the heel lifted the
// shoe stands on its tip, so the tip is kept inside the deck's outline (the editor's board: 79.5 x 20.5 cm, round
// ends), never further out than the game's own tip (T0). The whole foot moves; Fn = the ankle, moved with it.
// 2026-12-05 (owner: too little room across the deck): the point of the shoe "ahead" cm past the toe bone (0 = the ball,
// kShoeTipAhead = the tip) is kept inside the deck's outline, up to its very edge.
// 2026-12-05: anchor (a point of the toe bone, in its frame; may be null): that very point is the one kept inside, and
// point0 (may be null) the same point on the game's pose (else "ahead" past T0). True if the foot moved.
bool KeepShoePointOnDeck(FTr* cs, int n, const PelvisRig& r, int s, const BoardPose& b, const float F0[3], const float T0[3], float ahead, float Fn[3],
                         const float* anchor = nullptr, const float* point0 = nullptr) {
    float dx[3], dy[3], up[3];
    Axis(b.q, 0, dx); Axis(b.q, 1, dy); Axis(b.q, 2, up);
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]];
    float fw[3] = {T.px - F.px, T.py - F.py, T.pz - F.pz};   // the foot's forward, flat on the deck
    const float fu = Dot3(fw, up);
    for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
    const float l = Len3(fw);
    if (l < 1e-3f) return false;
    float tip[3];
    if (anchor) AnchorAt(cs, r, s, anchor, tip);
    else for (int k = 0; k < 3; k++) tip[k] = (&T.px)[k] + fw[k] / l * ahead;
    auto inDeck = [&](const float p[3], float& x, float& y) {
        x = (p[0] - b.p[0]) * dx[0] + (p[1] - b.p[1]) * dx[1] + (p[2] - b.p[2]) * dx[2];
        y = (p[0] - b.p[0]) * dy[0] + (p[1] - b.p[1]) * dy[1] + (p[2] - b.p[2]) * dy[2];
    };
    const float halfL = 39.75f, halfW = 10.25f, flat = halfL - halfW;
    auto halfWidth = [&](float x) {
        const float ax = std::fabs(x);
        if (ax <= flat) return halfW;
        const float d = ax - flat;
        return d >= halfW ? 0.f : std::sqrt(halfW * halfW - d * d);
    };
    float g0[3] = {T0[0] - F0[0], T0[1] - F0[1], T0[2] - F0[2]};   // the game's tip
    const float gu = Dot3(g0, up);
    for (int k = 0; k < 3; k++) g0[k] -= gu * up[k];
    const float gl = Len3(g0);
    float tip0[3];
    for (int k = 0; k < 3; k++) tip0[k] = point0 ? point0[k] : T0[k] + (gl > 1e-3f ? g0[k] / gl * ahead : 0.f);
    float x, y, x0, y0;
    inDeck(tip, x, y);
    inDeck(tip0, x0, y0);
    // along: inside the ends (or no further than the game's tip), then across: inside the outline at that x
    const float limX = std::fmax(halfL, std::fabs(x0));
    const float cx = x < -limX ? -limX : x > limX ? limX : x;
    const float limY = std::fmax(halfWidth(cx), std::fabs(y0));
    const float cy = y < -limY ? -limY : y > limY ? limY : y;
    if (std::fabs(cx - x) < 1e-3f && std::fabs(cy - y) < 1e-3f) return false;
    float sh[3];
    for (int k = 0; k < 3; k++) sh[k] = dx[k] * (cx - x) + dy[k] * (cy - y);
    for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += sh[0]; cs[i].py += sh[1]; cs[i].pz += sh[2]; }
    for (int k = 0; k < 3; k++) Fn[k] += sh[k];
    return true;
}

void KeepOnDeck(const BoardPose& b, const float from0[3], float Fn[3]) {
    float ax[3], ay[3];
    Axis(b.q, 0, ax); Axis(b.q, 1, ay);
    const float d0[3] = {from0[0] - b.p[0], from0[1] - b.p[1], from0[2] - b.p[2]};
    const float d1[3] = {Fn[0] - b.p[0], Fn[1] - b.p[1], Fn[2] - b.p[2]};
    const float lim[2] = {kDeckFootHalfLength, kDeckFootHalfWidth};
    const float* axes[2] = {ax, ay};
    for (int i = 0; i < 1; i++) {   // 2026-12-05: along the deck only; across, the ball is kept on it (KeepShoePointOnDeck)
        const float was = Dot3(d0, axes[i]), now = Dot3(d1, axes[i]);
        const float l = std::fmax(lim[i], std::fabs(was));
        const float c = now < -l ? -l : now > l ? l : now;
        for (int k = 0; k < 3; k++) Fn[k] += (c - now) * axes[i][k];
    }
}
// leg s re-solved so the ankle reaches F (clamped to the leg's reach). Fc = where the calf's rotation puts the ankle now.
// The knee keeps its side, the bone lengths are kept; out of reach, the foot and its toes are shifted to the reach.
void SolveLeg(FTr* cs, int n, const PelvisRig& r, int s, const float Fc[3], const float F[3]) {
    FTr &T = cs[r.thigh[s]], &K = cs[r.calf[s]];
    const float H[3] = {T.px, T.py, T.pz}, Kp[3] = {K.px, K.py, K.pz};
    const float hk[3] = {Kp[0] - H[0], Kp[1] - H[1], Kp[2] - H[2]};
    const float kf[3] = {Fc[0] - Kp[0], Fc[1] - Kp[1], Fc[2] - Kp[2]};
    const float L1 = Len3(hk), L2 = Len3(kf);
    float v[3] = {F[0] - H[0], F[1] - H[1], F[2] - H[2]};
    const float d = Len3(v);
    if (L1 < 1.f || L2 < 1.f || d < 1e-3f) return;
    const float u[3] = {v[0] / d, v[1] / d, v[2] / d};
    const float lo = std::fabs(L1 - L2) + 0.01f, hi = L1 + L2 - 0.01f;
    const float dc = d < lo ? lo : d > hi ? hi : d;
    const float a = (L1 * L1 - L2 * L2 + dc * dc) / (2.f * dc);
    const float hgt = std::sqrt(L1 * L1 - a * a > 0.f ? L1 * L1 - a * a : 0.f);
    // the knee keeps its side. 2026-12-08 (owner, the pelvis lowered a lot: "the knee turns over"; measured: 59-69 deg in
    // one cm of a foot pull): the side is the way the knee points from the leg's own hip -> ankle line (as it was),
    // no longer the thigh's direction, which went round to the other side of the new line once the hip came down near
    // the foot
    float kp[3] = {hk[0], hk[1], hk[2]};
    {
        const float hf[3] = {Fc[0] - H[0], Fc[1] - H[1], Fc[2] - H[2]};
        const float lhf = Len3(hf);
        if (lhf > 1e-3f) {
            const float o = Dot3(hk, hf) / (lhf * lhf);
            float side[3] = {hk[0] - o * hf[0], hk[1] - o * hf[1], hk[2] - o * hf[2]};
            // a bent leg: its bend says the side; an almost straight one: the thigh, as before (a smooth change between)
            const float ls = Len3(side), w = ls < 0.02f * L1 ? 0.f : ls > 0.1f * L1 ? 1.f : (ls - 0.02f * L1) / (0.08f * L1);
            if (w > 0.f) for (int k = 0; k < 3; k++) kp[k] = side[k] / ls * w + hk[k] / L1 * (1.f - w);
        }
    }
    const float ku = Dot3(kp, u);
    for (int k = 0; k < 3; k++) kp[k] -= ku * u[k];
    float lk = Len3(kp);
    if (lk < 1e-4f) {   // straight leg: bend toward the thigh's local +Y
        kp[0] = 0.f; kp[1] = 1.f; kp[2] = 0.f;
        QRotVec(TrQ(T), kp[0], kp[1], kp[2]);
        const float k2 = Dot3(kp, u);
        for (int k = 0; k < 3; k++) kp[k] -= k2 * u[k];
        lk = Len3(kp);
        if (lk < 1e-4f) return;
    }
    float Kn[3], Fn[3];
    for (int k = 0; k < 3; k++) { Kn[k] = H[k] + u[k] * a + kp[k] / lk * hgt; Fn[k] = H[k] + u[k] * dc; }
    const float hk1[3] = {Kn[0] - H[0], Kn[1] - H[1], Kn[2] - H[2]};
    const Quat qa = ArcQ(hk, hk1);
    const Quat qT2 = QNorm(QMul(qa, TrQ(T)));
    float kf0[3] = {kf[0], kf[1], kf[2]};   // the calf, turned with the thigh, then pointed at the new ankle
    QRotVec(qa, kf0[0], kf0[1], kf0[2]);
    const float kf1[3] = {Fn[0] - Kn[0], Fn[1] - Kn[1], Fn[2] - Kn[2]};
    const Quat qC2 = QNorm(QMul(ArcQ(kf0, kf1), QMul(qa, TrQ(K))));
    SetQ(T, qT2);
    SetQ(K, qC2);
    K.px = Kn[0]; K.py = Kn[1]; K.pz = Kn[2];
    const float sh[3] = {Fn[0] - F[0], Fn[1] - F[1], Fn[2] - F[2]};
    if (Len3(sh) > 1e-4f)
        for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += sh[0]; cs[i].py += sh[1]; cs[i].pz += sh[2]; }
}
} // namespace

bool ApplyKneeOut(FTr* cs, const PelvisRig& r, const float kneeDeg[2]) {
    if (!cs || !r.Ok()) return false;
    bool done = false;
    for (int s = 0; s < 2; s++) {
        const float deg = kneeDeg[s];
        if (!std::isfinite(deg) || std::fabs(deg) < 1e-3f) continue;
        FTr &T = cs[r.thigh[s]], &K = cs[r.calf[s]];
        const FTr &F = cs[r.foot[s]], &O = cs[r.thigh[1 - s]];
        const float H[3] = {T.px, T.py, T.pz};
        float u[3] = {F.px - H[0], F.py - H[1], F.pz - H[2]};
        const float d = Len3(u);
        if (d < 1.f) continue;
        for (float& x : u) x /= d;
        // the knee's direction off the hip -> ankle line, and "away from the other leg"
        float p[3] = {K.px - H[0], K.py - H[1], K.pz - H[2]};
        const float pu = p[0] * u[0] + p[1] * u[1] + p[2] * u[2];
        for (int k = 0; k < 3; k++) p[k] -= pu * u[k];
        if (Len3(p) < 1e-3f) continue;   // straight leg: no knee to turn
        const float out[3] = {H[0] - O.px, H[1] - O.py, H[2] - O.pz};
        const float t[3] = {u[1] * p[2] - u[2] * p[1], u[2] * p[0] - u[0] * p[2], u[0] * p[1] - u[1] * p[0]};   // where +angle moves it
        const float sign = (t[0] * out[0] + t[1] * out[1] + t[2] * out[2]) < 0.f ? -1.f : 1.f;
        const float half = 0.5f * sign * deg * 0.01745329252f, sn = std::sin(half);
        const Quat q = QNorm(Quat{u[0] * sn, u[1] * sn, u[2] * sn, std::cos(half)});
        float kv[3] = {K.px - H[0], K.py - H[1], K.pz - H[2]};
        QRotVec(q, kv[0], kv[1], kv[2]);
        const float d0[3] = {F.px - K.px, F.py - K.py, F.pz - K.pz};   // the shin before the turn
        SetQ(T, QNorm(QMul(q, TrQ(T))));
        K.px = H[0] + kv[0]; K.py = H[1] + kv[1]; K.pz = H[2] + kv[2];
        // 2026-12-08 (owner, Manual knee -35: the jeans twisted over the shoe, the heel collar out behind the shin;
        // measured 23 deg of ankle twist for 35 of knee). The foot stays, so the turn's twist about the shin itself went
        // into the ankle's skin (no twist bone). The shin now only swings to its new line (shortest arc): it keeps its
        // twist to the foot, and the knee (thigh -> shin) takes the turn.
        const float d1[3] = {F.px - K.px, F.py - K.py, F.pz - K.pz};
        SetQ(K, QNorm(QMul(ArcQ(d0, d1), TrQ(K))));
        done = true;
    }
    return done;
}

PelvisRig BuildPelvisRig(const std::vector<std::string>& names, const int* parents, int n) {
    PelvisRig r;
    if (n <= 0 || (int)names.size() < n) return r;
    auto find = [&](const char* s) { for (int i = 0; i < n; i++) if (names[i] == s) return i; return -1; };
    r.pelvis = find("AMXX_Pelvis");
    r.thigh[0] = find("AMXX_L_Thigh"); r.calf[0] = find("AMXX_L_Calf"); r.foot[0] = find("AMXX_L_Foot");
    r.thigh[1] = find("AMXX_R_Thigh"); r.calf[1] = find("AMXX_R_Calf"); r.foot[1] = find("AMXX_R_Foot");
    r.toe[0] = find("AMXX_L_Toe0"); r.toe[1] = find("AMXX_R_Toe0");
    if (!r.Ok()) return PelvisRig{};
    for (int s = 0; s < 2; s++)   // the chain must be thigh -> calf -> foot, under the pelvis
        if (parents[r.calf[s]] != r.thigh[s] || parents[r.foot[s]] != r.calf[s] || parents[r.thigh[s]] != r.pelvis) return PelvisRig{};
    r.moves.assign(n, 0);
    r.footSide.assign(n, -1);
    for (int i = 0; i < n; i++) {
        const int p = parents[i];
        if (i == r.foot[0]) r.footSide[i] = 0;
        else if (i == r.foot[1]) r.footSide[i] = 1;
        else if (p >= 0 && p < i) r.footSide[i] = r.footSide[p];
        const bool under = i == r.pelvis || (p >= 0 && p < i && r.moves[p]);
        r.moves[i] = under && r.footSide[i] < 0;
    }
    return r;
}

bool HipAxis(const FTr* cs, const PelvisRig& r, float out[3]) {
    if (!r.Ok() || !cs) return false;
    const FTr &L = cs[r.thigh[0]], &R = cs[r.thigh[1]];
    out[0] = L.px - R.px; out[1] = L.py - R.py; out[2] = L.pz - R.pz;
    const float l = Len3(out);
    if (l < 1e-3f) return false;
    for (int k = 0; k < 3; k++) out[k] /= l;
    return true;
}

void MirrorOffset(const float a[3], float v[3]) {
    const float d = v[0] * a[0] + v[1] * a[1] + v[2] * a[2];
    for (int k = 0; k < 3; k++) v[k] -= 2.f * d * a[k];
}

float PelvisReachScale(const FTr* cs, const PelvisRig& r, const float o[3]) {
    // largest s in [0, 1] such that, the pelvis moved by s * o, each foot stays within its leg's reach (feet planted)
    const float oo = o[0] * o[0] + o[1] * o[1] + o[2] * o[2];
    if (!(oo > 1e-8f)) return 1.f;
    float s = 1.f;
    for (int k = 0; k < 2; k++) {
        const FTr &T = cs[r.thigh[k]], &K = cs[r.calf[k]], &F = cs[r.foot[k]];
        const float hk[3] = {K.px - T.px, K.py - T.py, K.pz - T.pz}, kf[3] = {F.px - K.px, F.py - K.py, F.pz - K.pz};
        const float L1 = Len3(hk), L2 = Len3(kf);
        if (L1 < 1.f || L2 < 1.f) continue;
        const float hi = L1 + L2 - 0.5f;   // a hair short of a locked knee
        const float w[3] = {F.px - T.px, F.py - T.py, F.pz - T.pz};
        const float wo = w[0] * o[0] + w[1] * o[1] + w[2] * o[2], ww = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
        float sk;
        if (ww >= hi * hi) sk = wo > 0.f ? 1.f : 0.f;   // already stretched by the game: only toward the foot
        else sk = (wo + std::sqrt(wo * wo - oo * (ww - hi * hi))) / oo;
        if (sk < s) s = sk < 0.f ? 0.f : sk;
    }
    return s;
}

bool ApplyPelvisOffset(FTr* cs, int n, const PelvisRig& r, const float offIn[3]) {
    if (!cs || !r.Ok() || (int)r.moves.size() != n) return false;
    if (!(Len3(offIn) > 1e-3f) || !std::isfinite(offIn[0] + offIn[1] + offIn[2])) return false;
    // 2026-11-25: the pelvis never goes past the legs' reach (a crouch raised by 35 cm lifted the feet off the board)
    const float sc = PelvisReachScale(cs, r, offIn);
    const float off[3] = {offIn[0] * sc, offIn[1] * sc, offIn[2] * sc};
    if (!(Len3(off) > 1e-3f)) return false;
    float fPos[2][3];
    for (int s = 0; s < 2; s++) { const FTr& F = cs[r.foot[s]]; fPos[s][0] = F.px; fPos[s][1] = F.py; fPos[s][2] = F.pz; }
    for (int i = 0; i < n; i++) if (r.moves[i]) { cs[i].px += off[0]; cs[i].py += off[1]; cs[i].pz += off[2]; }
    for (int s = 0; s < 2; s++) {   // the foot keeps its place and orientation
        const float Fc[3] = {fPos[s][0] + off[0], fPos[s][1] + off[1], fPos[s][2] + off[2]};
        SolveLeg(cs, n, r, s, Fc, fPos[s]);
    }
    return true;
}

Quat RotVecQuat(const float rot[3]) {
    const float a = Len3(rot);
    if (!(a > 1e-4f) || !std::isfinite(a)) return QIdent;
    const float axis[3] = {rot[0] / a, rot[1] / a, rot[2] / a};
    return AxisAngle(axis, a);
}

void QuatRotVec(Quat q, float rot[3]) {
    q = QNorm(q);
    if (q.w < 0.f) q = Quat{-q.x, -q.y, -q.z, -q.w};
    const float s = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    const float k = s > 1e-6f ? 2.f * std::atan2(s, q.w) * 57.29578f / s : 0.f;
    rot[0] = q.x * k; rot[1] = q.y * k; rot[2] = q.z * k;
}

bool ApplyPelvisRotation(FTr* cs, int n, const PelvisRig& r, const float rot[3]) {
    if (!cs || !r.Ok() || (int)r.moves.size() != n) return false;
    const float a = Len3(rot);
    if (!(a > 1e-3f) || !std::isfinite(a)) return false;
    const Quat q = RotVecQuat(rot);
    const float o[3] = {cs[r.pelvis].px, cs[r.pelvis].py, cs[r.pelvis].pz};
    float fPos[2][3];
    for (int s = 0; s < 2; s++) { const FTr& F = cs[r.foot[s]]; fPos[s][0] = F.px; fPos[s][1] = F.py; fPos[s][2] = F.pz; }
    auto turned = [&](const float p[3], float out[3]) {
        float v[3] = {p[0] - o[0], p[1] - o[1], p[2] - o[2]};
        QRotVec(q, v[0], v[1], v[2]);
        for (int k = 0; k < 3; k++) out[k] = o[k] + v[k];
    };
    for (int i = 0; i < n; i++) {
        if (!r.moves[i]) continue;
        const float p[3] = {cs[i].px, cs[i].py, cs[i].pz};
        float m[3];
        turned(p, m);
        cs[i].px = m[0]; cs[i].py = m[1]; cs[i].pz = m[2];
        const Quat nq = QNorm(QMul(q, TrQ(cs[i])));
        cs[i].qx = nq.x; cs[i].qy = nq.y; cs[i].qz = nq.z; cs[i].qw = nq.w;
    }
    for (int s = 0; s < 2; s++) {   // the foot keeps its place and orientation
        float Fc[3];
        turned(fPos[s], Fc);
        SolveLeg(cs, n, r, s, Fc, fPos[s]);
    }
    return true;
}

// 2026-12-10 (owner, Manual_8: a foot across the tail rolled -32 floated 0.5-2 cm; two tries): measured against the
// surface's TANGENT PLANE under the sole's middle (the plane ConformFoot lays the sole on), not the surface under each
// edge: on a kick a flat sole dips into the curved surface without any roll (-2.2 cm on Manual_8), and raising the shoe
// for that floated it. Only the edge points over the deck's outline count (one past its side touches nothing).
float SoleEdgeOverDeck(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b) {
    if (!cs || r.toe[s] < 0) return 0.f;
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]];
    float sN[3];
    SoleNormal(F, cs[r.calf[s]], sN);
    const float A[3] = {F.px, F.py, F.pz}, B[3] = {T.px, T.py, T.pz};
    const float hh = (A[0] - B[0]) * sN[0] + (A[1] - B[1]) * sN[1] + (A[2] - B[2]) * sN[2];
    float H[3], fw[3];   // the heel's sole point under the ankle, at the toe bone's level; forward along the sole
    for (int c = 0; c < 3; c++) { H[c] = A[c] - sN[c] * hh; fw[c] = B[c] - H[c]; }
    float lat[3] = {sN[1] * fw[2] - sN[2] * fw[1], sN[2] * fw[0] - sN[0] * fw[2], sN[0] * fw[1] - sN[1] * fw[0]};
    const float ll = Len3(lat);
    if (!(ll > 1e-3f)) return 0.f;
    for (float& x : lat) x /= ll;
    float dx[3], dy[3], up[3];
    Axis(b.q, 0, dx);
    Axis(b.q, 1, dy);
    Axis(b.q, 2, up);
    float m[3];
    SoleMid(F, T, cs[r.calf[s]], m);
    const float dm[3] = {m[0] - b.p[0], m[1] - b.p[1], m[2] - b.p[2]};
    const float xm = Dot3(dm, dx), ym = Dot3(dm, dy), ks = DeckKickSlope(xm);
    float n[3] = {up[0] - dx[0] * ks, up[1] - dx[1] * ks, up[2] - dx[2] * ks};   // the surface's normal there
    const float nl = Len3(n);
    for (float& x : n) x /= nl;
    const float zs = kDeckTopOverFlipper + DeckKick(xm);
    const float S[3] = {b.p[0] + dx[0] * xm + dy[0] * ym + up[0] * zs, b.p[1] + dx[1] * xm + dy[1] * ym + up[1] * zs,
                        b.p[2] + dx[2] * xm + dy[2] * ym + up[2] * zs};
    const float halfL = kDeckFootHalfLength + 8.f, halfW = kDeckFootHalfWidth, flatL = halfL - halfW;
    float low = 1e9f;
    for (int k = 0; k < 4; k++) {
        const float* P = k < 2 ? B : H;
        const float w = (k < 2 ? kShoeHalfWidth : kShoeHeelHalfWidth) * (k % 2 ? 1.f : -1.f);
        const float e[3] = {P[0] + lat[0] * w, P[1] + lat[1] * w, P[2] + lat[2] * w};
        const float d[3] = {e[0] - b.p[0], e[1] - b.p[1], e[2] - b.p[2]};
        const float ax = std::fabs(Dot3(d, dx)), ay = std::fabs(Dot3(d, dy));
        const bool over = ax <= flatL ? ay <= halfW : (ax - flatL) * (ax - flatL) + ay * ay <= halfW * halfW;
        const float de[3] = {e[0] - S[0], e[1] - S[1], e[2] - S[2]};
        if (over) low = std::fmin(low, Dot3(de, n));
    }
    return low < 1e8f ? low : 0.f;   // no edge over the deck: nothing to raise
}

// riseUp (the automatic seating): the rise goes along it (the deck's up), also on the deck (seated first, then raised;
// never into the deck); null: along the game's sole normal, and only without a deck (as before)
// freeOnTop (with board and riseUp): seated without its lift and roll, raised, then rolled and lifted as in the air
// (about the ankle, roll up to kFootRollFreeMax): a raised foot the game holds on the deck
static bool ApplyBoardFeetImpl(FTr* cs, int n, const PelvisRig& r, const BoardFeet& f, const BoardPose* board, FeetProbe* probe, SoleTilt tilt, bool inAir,
                               const float* riseUp = nullptr, bool freeOnTop = false, float* pastOut = nullptr, float* toePast = nullptr) {
    freeOnTop = freeOnTop && board && riseUp;
    // slideOff (the automatic seating, on the deck): what the deck's outline takes back from a slide is given back at
    // the end, the seated shoe carried on in the deck's plane (it leaves the deck where it is pulled, no jump);
    // pastOut[s] = how far (cm)
    const bool slideOff = board && riseUp;
    const bool flat = tilt == SoleTilt::FlatOnDeck;
    if (!cs || !r.Ok() || (int)r.footSide.size() != n) return false;
    bool done = false;
    std::vector<FTr> keep;   // the foot and its toes as the game had them (each try starts again from them)
    for (int s = 0; s < 2; s++) {
        float soleSide = 1.f;   // 2026-12-10: the side of the game's own sole (SoleNormal), before anything is changed
        {
            const FTr &Fg = cs[r.foot[s]], &Kg = cs[r.calf[s]];
            float x[3];
            Axis(TrQ(Fg), 0, x);
            const float k[3] = {Kg.px - Fg.px, Kg.py - Fg.py, Kg.pz - Fg.pz};
            soleSide = Dot3(x, k) < 0.f ? -1.f : 1.f;
        }
        const SoleSignScope soleScope(soleSide);
        const float sl0 = std::isfinite(f.slide[s][0]) ? f.slide[s][0] : 0.f, sl1 = std::isfinite(f.slide[s][1]) ? f.slide[s][1] : 0.f;
        const float turn = std::isfinite(f.turn[s]) ? f.turn[s] : 0.f;
        float lift = std::isfinite(f.lift[s]) ? f.lift[s] : 0.f;
        lift = lift > kHeelLiftMax ? kHeelLiftMax : lift < -kTipLiftMax ? -kTipLiftMax : lift;
        if (r.toe[s] < 0) lift = 0.f;
        const float rollMax = board && !freeOnTop ? kFootRollMax : kFootRollFreeMax;   // 2026-12-08: a foot not seated turns further
        const float roll = std::isfinite(f.roll[s]) ? std::max(-rollMax, std::min(rollMax, f.roll[s])) : 0.f;
        const float on = std::isfinite(f.on[s]) ? std::max(0.f, std::min(1.f, f.on[s])) : 1.f;
        if (!f.Side(s)) continue;
        // a foot attached only partly goes back toward the pose given: its leg bones, each in its parent's frame, kept in
        // fixed buffers (this runs in the pose hook: no allocation)
        constexpr int kLegBones = 16;
        struct Local { int i, p; Quat q; float off[3]; } before[kLegBones];
        int nLeg = 0;
        auto localOf = [&](int i, int p) {
            Local l{i, p, QMul(QInv(TrQ(cs[p])), TrQ(cs[i])), {cs[i].px - cs[p].px, cs[i].py - cs[p].py, cs[i].pz - cs[p].pz}};
            QRotVec(QInv(TrQ(cs[p])), l.off[0], l.off[1], l.off[2]);
            return l;
        };
        if (on < 0.999f) {   // parents first: the leg, then the toes
            before[nLeg++] = localOf(r.thigh[s], r.pelvis);
            before[nLeg++] = localOf(r.calf[s], r.thigh[s]);
            before[nLeg++] = localOf(r.foot[s], r.calf[s]);
            for (int i = 0; i < n && nLeg < kLegBones; i++) if (r.footSide[i] == s && i != r.foot[s]) before[nLeg++] = localOf(i, r.foot[s]);
        }
        const FTr& Fb = cs[r.foot[s]];
        auto rollFoot = [&]() {   // the foot rolls about ankle -> toe: the ankle does not move
            const FTr& Fa = cs[r.foot[s]];
            float a[3] = {cs[r.toe[s]].px - Fa.px, cs[r.toe[s]].py - Fa.py, cs[r.toe[s]].pz - Fa.pz};
            const float len = Len3(a);
            if (len <= 1.f) return;
            for (float& x : a) x /= len;
            const Quat q = AxisAngle(a, roll);
            const float o[3] = {Fa.px, Fa.py, Fa.pz};
            for (int i = 0; i < n; i++) {
                if (r.footSide[i] != s) continue;
                float p[3] = {cs[i].px - o[0], cs[i].py - o[1], cs[i].pz - o[2]};
                QRotVec(q, p[0], p[1], p[2]);
                cs[i].px = o[0] + p[0]; cs[i].py = o[1] + p[1]; cs[i].pz = o[2] + p[2];
                SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
            }
        };
        if (roll != 0.f && r.toe[s] >= 0 && !freeOnTop) rollFoot();
        const float F0[3] = {Fb.px, Fb.py, Fb.pz};
        float T0[3] = {0.f, 0.f, 0.f};   // the toe as the game had it
        if (r.toe[s] >= 0) { T0[0] = cs[r.toe[s]].px; T0[1] = cs[r.toe[s]].py; T0[2] = cs[r.toe[s]].pz; }
        keep.assign(cs, cs + n);
        const Quat qf = TrQ(Fb);
        float ax[3];
        TurnAxis(qf, board, ax);
        const Quat qt = AxisAngle(ax, turn);
        // the whole placement for a share k of the slide; Fn = where the ankle ends
        float tipL[3] = {}, heelL[3] = {}, kUsed = 1.f;
        bool shoe = false;
        float mid0[3];   // the middle of the game's sole (the slope there is the one the game's foot lies on)
        if (r.toe[s] >= 0) SoleMid(keep[r.foot[s]], keep[r.toe[s]], keep[r.calf[s]], mid0);
        else for (int k = 0; k < 3; k++) mid0[k] = F0[k];
        // 2026-12-08: the rise, along the game's sole normal (no deck only: a snapped sole is seated on the deck)
        float rise = (board && !riseUp) || !std::isfinite(f.rise[s]) ? 0.f : std::max(kFootRiseMin, std::min(kFootRiseMax, f.rise[s]));
        if (board) rise = std::max(0.f, rise);
        float riseDir[3] = {0.f, 0.f, 0.f};
        if (rise != 0.f) {
            if (riseUp) for (int c = 0; c < 3; c++) riseDir[c] = riseUp[c];
            else FootUp(cs, r, s, nullptr, riseDir);
        }
        float back[3] = {0.f, 0.f, 0.f};   // slideOff: the slide the deck's outline took back (deck's plane)
        float slideV[3] = {0.f, 0.f, 0.f};
        float bu0[3] = {0.f, 0.f, 1.f};
        if (board) Axis(board->q, 2, bu0);
        auto took = [&](const float before[3], const float after[3]) {
            float d[3] = {before[0] - after[0], before[1] - after[1], before[2] - after[2]};
            const float u = Dot3(d, bu0);
            for (int c = 0; c < 3; c++) back[c] += d[c] - u * bu0[c];
        };
        auto place = [&](float k, float Fn[3], float kr = 1.f) {   // kr: share of the rise (2026-12-10)
            kUsed = k;
            const float rz = rise * kr;
            shoe = false;
            back[0] = back[1] = back[2] = 0.f;
            for (int i = 0; i < n; i++) if (r.footSide[i] == s) cs[i] = keep[i];
            float v[3];
            SlideVector(qf, board, sl0 * k, sl1 * k, v);
            for (int c = 0; c < 3; c++) slideV[c] = v[c];
            for (int c = 0; c < 3; c++) Fn[c] = F0[c] + v[c];
            if (board) { const float b0[3] = {Fn[0], Fn[1], Fn[2]}; KeepOnDeck(*board, F0, Fn); took(b0, Fn); }
            for (int i = 0; i < n; i++) {   // the foot and its toes: turned about the ankle, then slid
                if (r.footSide[i] != s) continue;
                float p[3] = {cs[i].px - F0[0], cs[i].py - F0[1], cs[i].pz - F0[2]};
                QRotVec(qt, p[0], p[1], p[2]);
                cs[i].px = Fn[0] + p[0]; cs[i].py = Fn[1] + p[1]; cs[i].pz = Fn[2] + p[2];
                SetQ(cs[i], QNorm(QMul(qt, TrQ(cs[i]))));
            }
            if (rz != 0.f && !board) {   // the whole shoe, its tilt kept
                for (int c = 0; c < 3; c++) Fn[c] += riseDir[c] * rz;
                for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += riseDir[0] * rz; cs[i].py += riseDir[1] * rz; cs[i].pz += riseDir[2] * rz; }
            }
            if (board && r.toe[s] >= 0) {   // the middle of the sole stays on the deck (2026-12-05, review: SoleMid, the
                float m[3], mL[3];          // point the snap's roll uses, no longer the ankle -> ball line flat on the deck)
                SoleMid(cs[r.foot[s]], cs[r.toe[s]], cs[r.calf[s]], m);
                const FTr& T = cs[r.toe[s]];
                for (int c = 0; c < 3; c++) mL[c] = m[c] - (&T.px)[c];
                QRotVec(QInv(TrQ(T)), mL[0], mL[1], mL[2]);
                const float b0[3] = {Fn[0], Fn[1], Fn[2]};
                KeepShoePointOnDeck(cs, n, r, s, *board, F0, T0, -kFlatFootHold, Fn, mL, mid0);
                took(b0, Fn);
            }
            // 2026-12-05 (owner: the contact point must stay exactly where it is while the heel rises): ONE anchor, the
            // shoe's tip, taken here (after the slide and turn) and used by the snap, the outline and the heel lift
            float up[3];
            FootUp(cs, r, s, nullptr, up);   // 2026-12-05: on the sole's own plane (a point of the shoe's sole)
            const bool anchored = ShoeTipAnchor(cs, r, s, up, tipL);
            if (board && anchored) { ConformFoot(cs, n, r, s, *board, tipL, mid0, Fn, heelL, flat); shoe = true; }   // snapped onto the deck's surface
            // 2026-12-10 (owner: a foot on its tip, heel up, slid to one edge but stopped at the deck's middle going the
            // other way): with the automatic seating (slideOff) a slide past the outline goes on, a flat foot's as a heel-up
            // one's; the tip was still held inside the outline here (the shoe lies across the deck: tip at the edge with
            // the ankle near the middle) and only part of that was given back. Not held there any more (snap clips: as before)
            if (board && anchored && lift > 1e-3f && !freeOnTop && !slideOff) {
                // heel up: the anchor kept inside the deck's outline BEFORE the lift (the lift no longer moves it); moved
                // there in the deck's plane, it is snapped again at its new spot (the roll: the change of slope since the
                // pose just before that move). 2026-12-05: up to 3 passes, the snap's roll and pitch on a kick move the
                // anchor a little again (0.4 cm past the deck's end on the nose in the offline test with one pass); each
                // pass measures from the pose before its own move (they all used the first one: the roll could add up)
                for (int pass = 0; pass < 3; pass++) {
                    float mid1[3];
                    SoleMid(cs[r.foot[s]], cs[r.toe[s]], cs[r.calf[s]], mid1);
                    const float b0[3] = {Fn[0], Fn[1], Fn[2]};
                    if (!KeepShoePointOnDeck(cs, n, r, s, *board, F0, T0, kShoeTipAhead, Fn, tipL)) break;
                    took(b0, Fn);
                    ConformFoot(cs, n, r, s, *board, tipL, mid1, Fn, heelL, flat);
                }
            }
            if (std::fabs(lift) >= 1e-3f && !freeOnTop) LiftFoot(cs, n, r, s, lift, board, Fn, anchored ? tipL : nullptr, inAir && !board);
            if (board && anchored && lift > 1e-3f && !freeOnTop) {   // heel up: the whole shoe TipHeelUpDrop lower along the deck's up (pelvis.h),
                float bu[3];                            // so the tip goes down where it stands (heel and ball are off the deck)
                Axis(board->q, 2, bu);
                const float d = TipHeelUpDrop(lift);
                for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px -= bu[0] * d; cs[i].py -= bu[1] * d; cs[i].pz -= bu[2] * d; }
                for (int c = 0; c < 3; c++) Fn[c] -= bu[c] * d;
            }
            if (board && anchored && !freeOnTop && r.toe[s] >= 0) {   // 2026-12-10: rolled past 8 deg, on its edge (pelvis.h)
                const float w = RollEdgeWeight(roll);
                const float d = w > 0.f ? -SoleEdgeOverDeck(cs, r, s, *board) * w : 0.f;
                if (d > 0.f) {
                    float bu[3];
                    Axis(board->q, 2, bu);
                    for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += bu[0] * d; cs[i].py += bu[1] * d; cs[i].pz += bu[2] * d; }
                    for (int c = 0; c < 3; c++) Fn[c] += bu[c] * d;
                }
            }
            if (rz != 0.f && board) {   // seated, then the whole shoe raised as it is (the automatic seating)
                for (int c = 0; c < 3; c++) Fn[c] += riseDir[c] * rz;
                for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += riseDir[0] * rz; cs[i].py += riseDir[1] * rz; cs[i].pz += riseDir[2] * rz; }
            }
            if (slideOff) {   // only what was taken along the slide itself (a seated foot is still held on the deck as before)
                const float lv = Len3(slideV);
                const float along = lv > 1e-3f ? std::fmax(0.f, std::fmin(lv, Dot3(back, slideV) / lv)) : 0.f;
                for (int c = 0; c < 3; c++) back[c] = lv > 1e-3f ? slideV[c] / lv * along : 0.f;
            }
            if (slideOff && Len3(back) > 1e-3f) {   // carried on past the outline, as it is
                for (int c = 0; c < 3; c++) Fn[c] += back[c];
                for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px += back[0]; cs[i].py += back[1]; cs[i].pz += back[2]; }
            }
            if (freeOnTop) {   // then rolled and lifted as in the air: the toes do not bend, the ankle stays
                if (roll != 0.f && r.toe[s] >= 0) rollFoot();
                if (std::fabs(lift) >= 1e-3f) LiftFoot(cs, n, r, s, lift, nullptr, Fn, nullptr, true);
            }
        };
        // 2026-12-05 (owner: the sole left the deck near the nose): a slide the leg cannot reach is shortened until it can
        // (else the leg solve below lifts the foot off the deck toward the hip)
        const FTr &T = cs[r.thigh[s]], &K = cs[r.calf[s]];
        const float hk[3] = {K.px - T.px, K.py - T.py, K.pz - T.pz}, kf[3] = {F0[0] - K.px, F0[1] - K.py, F0[2] - K.pz};
        const float H[3] = {T.px, T.py, T.pz};
        float reach = Len3(hk) + Len3(kf) - 0.2f;
        auto dist = [&](const float p[3]) { const float d[3] = {p[0] - H[0], p[1] - H[1], p[2] - H[2]}; return Len3(d); };
        auto reachable = [&](const float p[3]) { return dist(p) <= reach; };
        float Fn[3];
        place(1.f, Fn);
        float kr = 1.f;   // the share of the rise used
        if (!reachable(Fn) && rise != 0.f) {
            // 2026-12-10 (owner: "the rise as low as the skeleton allows"): a rise the leg cannot reach is shortened first
            // (the foot stops with the leg straight), never further from the hip than the foot without it
            float F0r[3];
            place(1.f, F0r, 0.f);
            const float reachR = std::max(reach, dist(F0r));
            float lo = 0.f, hi = 1.f;
            for (int it = 0; it < 12; it++) {
                const float mid = 0.5f * (lo + hi);
                place(1.f, Fn, mid);
                (dist(Fn) <= reachR ? lo : hi) = mid;
            }
            kr = lo;
            place(1.f, Fn, kr);
        }
        if (!reachable(Fn) && (std::fabs(sl0) >= 1e-3f || std::fabs(sl1) >= 1e-3f)) {
            // 2026-12-09 (owner: Ollie_RGS_regular_2, the foot jumped at the pop): the game's own leg was stretched to its
            // reach, so even no slide was out of it and the whole slide went at once (8 cm in 1 ms). The slide may go as far
            // as the foot without it is (never further from the hip than that): it shortens smoothly
            float F0n[3];
            place(0.f, F0n, kr);
            reach = std::max(reach, dist(F0n));
            float lo = 0.f, hi = 1.f;
            for (int it = 0; it < 12; it++) {
                const float mid = 0.5f * (lo + hi);
                place(mid, Fn, kr);
                (reachable(Fn) ? lo : hi) = mid;
            }
            place(lo, Fn, kr);
        }
        SolveLeg(cs, n, r, s, F0, Fn);
        // 2026-12-10 (owner, Manual_RGS_regular_6, heel up: "once the tip passes the middle the foot goes through the
        // board"; measured on the drawn shoe: up to 5.2 cm inside the deck): pastOut said how far the shoe was CARRIED
        // past the outline, and from 2 cm on the foot was lifted as in the air (about its ankle), so the toes, still over
        // the deck, went down into it. It now says how far the WHOLE shoe is off the deck: its heel, ball and tip all past
        // the outline (0 while one of them is still over the deck)
        if (pastOut) {
            float past = 0.f;
            if (Len3(back) > 1e-3f && board && r.toe[s] >= 0) {
                const FTr &Fp = cs[r.foot[s]], &Tp = cs[r.toe[s]];
                float sN[3];
                SoleNormal(Fp, cs[r.calf[s]], sN);
                const float A[3] = {Fp.px, Fp.py, Fp.pz}, B[3] = {Tp.px, Tp.py, Tp.pz};
                const float hh = (A[0] - B[0]) * sN[0] + (A[1] - B[1]) * sN[1] + (A[2] - B[2]) * sN[2];
                float H[3], tip[3];
                for (int c = 0; c < 3; c++) H[c] = A[c] - sN[c] * hh;
                if (shoe) AnchorAt(cs, r, s, tipL, tip);
                else for (int c = 0; c < 3; c++) tip[c] = B[c];
                float dxb[3], dyb[3];
                Axis(board->q, 0, dxb); Axis(board->q, 1, dyb);
                const float halfL = 39.75f, halfW = 10.25f, flatL = halfL - halfW;
                auto outside = [&](const float p[3]) {   // cm past the deck's rounded outline (0 over it)
                    const float d[3] = {p[0] - board->p[0], p[1] - board->p[1], p[2] - board->p[2]};
                    const float x = std::fabs(Dot3(d, dxb)), y = std::fabs(Dot3(d, dyb));
                    if (x <= flatL) return std::fmax(0.f, y - halfW);
                    return std::fmax(0.f, std::sqrt((x - flatL) * (x - flatL) + y * y) - halfW);
                };
                past = std::fmin(outside(H), std::fmin(outside(B), outside(tip)));
            }
            pastOut[s] = past;
        }
        if (toePast && board && r.toe[s] >= 0) {
            float dxb[3], dyb[3];
            Axis(board->q, 0, dxb); Axis(board->q, 1, dyb);
            auto outsideBy = [&](const float p[3]) {
                const float d[3] = {p[0] - board->p[0], p[1] - board->p[1], p[2] - board->p[2]};
                const float halfW = 10.25f, flatL = 39.75f - halfW, x = std::fabs(Dot3(d, dxb)), y = std::fabs(Dot3(d, dyb));
                if (x <= flatL) return std::fmax(0.f, y - halfW);
                return std::fmax(0.f, std::sqrt((x - flatL) * (x - flatL) + y * y) - halfW);
            };
            const float B[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
            float tp[3];
            if (shoe) AnchorAt(cs, r, s, tipL, tp);
            else for (int c = 0; c < 3; c++) tp[c] = B[c];
            toePast[s] = std::fmin(outsideBy(B), outsideBy(tp));
        }
        if (on < 0.999f) {   // on the way between free and attached
            // down the chain, each bone in its parent's frame (as Player::BlendLegsToward: blending the positions
            // themselves cuts the arcs and shortens the leg)
            Local placed[kLegBones];
            for (int k = 0; k < nLeg; k++) placed[k] = localOf(before[k].i, before[k].p);   // all read before any is rebuilt
            for (int k = 0; k < nLeg; k++) {
                const Local &a = before[k], &b = placed[k];
                const int i = a.i, p = a.p;
                float o[3] = {a.off[0] + (b.off[0] - a.off[0]) * on, a.off[1] + (b.off[1] - a.off[1]) * on, a.off[2] + (b.off[2] - a.off[2]) * on};
                QRotVec(TrQ(cs[p]), o[0], o[1], o[2]);
                cs[i].px = cs[p].px + o[0]; cs[i].py = cs[p].py + o[1]; cs[i].pz = cs[p].pz + o[2];
                SetQ(cs[i], QNorm(QMul(TrQ(cs[p]), QSlerp(a.q, b.q, on))));
            }
        }
        done = true;
        if (probe && board && shoe) {
            float dx[3], dy[3], up[3];
            Axis(board->q, 0, dx); Axis(board->q, 1, dy); Axis(board->q, 2, up);
            auto deck = [&](int bone, const float loc[3], float& x, float& y, float& g) {
                float p[3] = {loc[0], loc[1], loc[2]};
                QRotVec(TrQ(cs[bone]), p[0], p[1], p[2]);
                const float d[3] = {cs[bone].px + p[0] - board->p[0], cs[bone].py + p[1] - board->p[1], cs[bone].pz + p[2] - board->p[2]};
                x = Dot3(d, dx); y = Dot3(d, dy);
                g = Dot3(d, up) - kDeckTopOverFlipper - DeckKick(x);
            };
            const float zero[3] = {0.f, 0.f, 0.f};
            float y;
            probe->on[s] = true;
            probe->k[s] = kUsed;
            deck(r.foot[s], heelL, probe->heelX[s], y, probe->heelGap[s]);
            deck(r.toe[s], zero, probe->ballX[s], y, probe->ballGap[s]);
            deck(r.toe[s], tipL, probe->tipX[s], probe->tipY[s], probe->tipGap[s]);
        }
    }
    return ApplyKneeOut(cs, r, f.knee) || done;
}

// 2026-12-08 (owner: "Feet snap the board" automatic, each foot on its own, by how near its sole is to the deck): how
// far the lowest of the shoe's heel, ball and tip is over the deck's surface (cm; far off the deck's outline: kSeatNone)
// over (optional): true when at least one of those points is over the deck's outline (the gap is then measured)
static float SoleGapImpl(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b, bool* over) {
    if (over) *over = false;
    if (r.toe[s] < 0) return kSeatNone;
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]];
    float sN[3];
    SoleNormal(F, cs[r.calf[s]], sN);
    const float A[3] = {F.px, F.py, F.pz}, B[3] = {T.px, T.py, T.pz};
    const float h = (A[0] - B[0]) * sN[0] + (A[1] - B[1]) * sN[1] + (A[2] - B[2]) * sN[2];
    float H[3], fwd[3];
    for (int k = 0; k < 3; k++) { H[k] = A[k] - sN[k] * h; fwd[k] = B[k] - H[k]; }
    const float lf = Len3(fwd);
    if (lf < 1e-3f) return kSeatNone;
    float Tip[3];
    for (int k = 0; k < 3; k++) Tip[k] = B[k] + fwd[k] / lf * kShoeTipAhead;
    float dx[3], dy[3], up[3];
    Axis(b.q, 0, dx); Axis(b.q, 1, dy); Axis(b.q, 2, up);
    float g = 1e9f;
    const float* pts[3] = {H, B, Tip};
    for (const float* p : pts) {
        const float d[3] = {p[0] - b.p[0], p[1] - b.p[1], p[2] - b.p[2]};
        const float x = Dot3(d, dx), y = Dot3(d, dy);
        if (std::fabs(x) > kDeckFootHalfLength + 8.f + 4.f || std::fabs(y) > kDeckFootHalfWidth + 4.f) continue;   // past the deck
        g = std::fmin(g, Dot3(d, up) - kDeckTopOverFlipper - kSoleOverDeck - DeckKick(x));
    }
    if (g > 1e8f) return kSeatNone;
    if (over) *over = true;
    return g;
}
float SoleGapOverDeck(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b) { return SoleGapImpl(cs, r, s, b, nullptr); }

float SeatWeight(float gap) {
    if (gap <= kSeatFull) return 1.f;
    if (gap >= kSeatNone) return 0.f;
    const float u = (kSeatNone - gap) / (kSeatNone - kSeatFull);
    return u * u * (3.f - 2.f * u);
}

static float Smooth01(float u) { u = u < 0.f ? 0.f : u > 1.f ? 1.f : u; return u * u * (3.f - 2.f * u); }

float DeckTrust(Quat deck, Quat board) {
    const float d = std::fabs(deck.x * board.x + deck.y * board.y + deck.z * board.z + deck.w * board.w);
    const float ang = 2.f * std::acos(d > 1.f ? 1.f : d) * 57.29578f;
    return Smooth01((kSeatTurnNone - ang) / (kSeatTurnNone - kSeatTurnFull));
}

float SeatTarget(float gap, float trust) {
    const float under = Smooth01((gap - kSeatSunkNone) / (kSeatSunkFull - kSeatSunkNone));
    return SeatWeight(gap) * under * (trust < 0.f ? 0.f : trust > 1.f ? 1.f : trust);
}

// leg s of out (thigh, calf, foot, toes) set between a (w = 0) and b (w = 1), each bone in its parent's frame, rebuilt
// down from out's pelvis (the same in all three). out may be a or b.
static void BlendLegChain(FTr* out, const FTr* a, const FTr* b, float w, const PelvisRig& r, int s, int n) {
    int chain[16], nc = 0;
    chain[nc++] = r.thigh[s];
    chain[nc++] = r.calf[s];
    chain[nc++] = r.foot[s];
    for (int i = 0; i < n && nc < 16; i++) if (r.footSide[i] == s && i != r.foot[s]) chain[nc++] = i;
    auto parentOf = [&](int i) { return i == r.thigh[s] ? r.pelvis : i == r.calf[s] ? r.thigh[s] : i == r.foot[s] ? r.calf[s] : r.foot[s]; };
    if (w <= 0.f || w >= 1.f) {
        const FTr* src = w >= 1.f ? b : a;
        if (src != out) for (int k = 0; k < nc; k++) out[chain[k]] = src[chain[k]];
        return;
    }
    Quat lq[16];
    float lp[16][3];
    for (int k = 0; k < nc; k++) {   // all read before any is rebuilt
        const int i = chain[k], p = parentOf(i);
        Quat qa = QMul(QInv(TrQ(a[p])), TrQ(a[i])), qb = QMul(QInv(TrQ(b[p])), TrQ(b[i]));
        float pa[3] = {a[i].px - a[p].px, a[i].py - a[p].py, a[i].pz - a[p].pz};
        float pb[3] = {b[i].px - b[p].px, b[i].py - b[p].py, b[i].pz - b[p].pz};
        QRotVec(QInv(TrQ(a[p])), pa[0], pa[1], pa[2]);
        QRotVec(QInv(TrQ(b[p])), pb[0], pb[1], pb[2]);
        lq[k] = QSlerp(qa, qb, w);
        for (int c = 0; c < 3; c++) lp[k][c] = pa[c] + (pb[c] - pa[c]) * w;
    }
    for (int k = 0; k < nc; k++) {
        const int i = chain[k], p = parentOf(i);
        float o[3] = {lp[k][0], lp[k][1], lp[k][2]};
        QRotVec(TrQ(out[p]), o[0], o[1], o[2]);
        out[i].px = out[p].px + o[0]; out[i].py = out[p].py + o[1]; out[i].pz = out[p].pz + o[2];
        SetQ(out[i], QNorm(QMul(TrQ(out[p]), lq[k])));
    }
}

// 2026-12-11 (owner: "lift the heel with the green ring: the sole bends on its tip, and the tip stays on the deck"; measured
// on KickFlip_7, frame 46: the foot 70 % seated, so "seated" (pivot on the tip) and "in the air" (pivot at the ankle) were
// blended once finished, and the tip ended 6 cm in the deck at 55 deg). Below full seat the heel / toe lift is now put on
// the already blended foot, once: the pivot goes to the tip (toes up: to the heel) by the seat weight, and further only
// where turning about the ankle would take the sole into the deck. c = 1 is the seated lift, c = 0 the one in the air.
static void LiftOnDeck(FTr* cs, int n, const PelvisRig& r, int s, float lift, const BoardPose& b, float seated, float trust, const float anchor[3]) {
    float sN[3];
    SoleNormal(cs[r.foot[s]], cs[r.calf[s]], sN);
    const float A[3] = {cs[r.foot[s]].px, cs[r.foot[s]].py, cs[r.foot[s]].pz}, B[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
    const float h = (A[0] - B[0]) * sN[0] + (A[1] - B[1]) * sN[1] + (A[2] - B[2]) * sN[2];
    float H[3], T[3], v[3];
    for (int k = 0; k < 3; k++) { H[k] = A[k] - sN[k] * h; v[k] = B[k] - A[k]; }
    AnchorAt(cs, r, s, anchor, T);
    float L[3] = {sN[1] * v[2] - sN[2] * v[1], sN[2] * v[0] - sN[0] * v[2], sN[0] * v[1] - sN[1] * v[0]};   // + : the toes go down
    const float l = Len3(L);
    if (l < 1e-3f) return;
    for (float& x : L) x /= l;
    float dx[3], dy[3], up[3];
    Axis(b.q, 0, dx); Axis(b.q, 1, dy); Axis(b.q, 2, up);
    auto local = [&](const float p[3], float& x, float& y, float& z) {
        const float d[3] = {p[0] - b.p[0], p[1] - b.p[1], p[2] - b.p[2]};
        x = Dot3(d, dx); y = Dot3(d, dy); z = Dot3(d, up);
    };
    auto outside = [&](const float p[3]) {   // cm past the deck's rounded outline (0 over it)
        float x, y, z;
        local(p, x, y, z);
        const float halfW = 10.25f, flatL = 39.75f - halfW, ax = std::fabs(x), ay = std::fabs(y);
        if (ax <= flatL) return std::fmax(0.f, ay - halfW);
        return std::fmax(0.f, std::sqrt((ax - flatL) * (ax - flatL) + ay * ay) - halfW);
    };
    auto gapOf = [&](const float p[3]) {   // cm over the surface the feet seat on
        float x, y, z;
        local(p, x, y, z);
        return z - kDeckTopOverFlipper - kSoleOverDeck - DeckKick(x);
    };
    // what can touch: heel up, the sole from the ball to the tip; toes up, the heel. Each of those points asks for the least
    // pivot that keeps it out of the deck, less the farther it is past the outline (faded over 4 cm), and the most asked
    // wins. 2026-12-11 (review): ONE point was picked, the farthest toward the tip still over the deck: with the ball already
    // off it, that went from the tip to the ball as the tip left and the foot jumped (8 cm for 0.005 cm of slide). A
    // maximum of values that move without a jump cannot jump.
    const float* P1 = lift > 0.f ? T : H;
    const float toeTilt = lift > 0.f ? std::fmax(kToeLiftShare * lift, std::fmin(lift, kToeCapTilt)) : lift;
    auto angle = [&](float c) { return lift > 0.f ? (1.f - c) * lift + c * toeTilt : lift; };   // the shoe's turn at pivot c
    // the point Q once the shoe has turned about the pivot c
    auto turned = [&](const float Q[3], float c, float p[3]) {
        float P[3];
        for (int k = 0; k < 3; k++) { P[k] = A[k] + (P1[k] - A[k]) * c; p[k] = Q[k] - P[k]; }
        QRotVec(AxisAngle(L, angle(c)), p[0], p[1], p[2]);
        for (int k = 0; k < 3; k++) p[k] += P[k];
    };
    constexpr int kSteps = 20;   // 0.47 cm apart; the same points whatever the foot does (picking them would jump)
    float Q[kSteps + 2][3], there[kSteps + 2], asked = 0.f;
    int nq = lift > 0.f ? kSteps + 1 : 1;
    for (int i = 0; i < nq; i++)
        for (int k = 0; k < 3; k++) Q[i][k] = lift > 0.f ? B[k] + (T[k] - B[k]) * ((float)i / kSteps) : H[k];
    // and where the sole leaves the deck, between two of those: there only with the ball on it and the tip off it, it comes
    // in and goes out on the ball or the tip, which are candidates themselves
    if (lift > 0.f && outside(B) <= 0.f && outside(T) > 0.f) {
        float lo = 0.f, hi = 1.f;
        for (int it = 0; it < 12; it++) {
            const float mid = 0.5f * (lo + hi);
            for (int k = 0; k < 3; k++) Q[nq][k] = B[k] + (T[k] - B[k]) * mid;
            (outside(Q[nq]) > 0.f ? hi : lo) = mid;
        }
        for (int k = 0; k < 3; k++) Q[nq][k] = B[k] + (T[k] - B[k]) * lo;
        nq++;
    }
    for (int i = 0; i < nq; i++) {
        const float g = gapOf(Q[i]);
        // off the deck: nothing to touch; far under the surface: the foot is not on this deck (as SeatTarget)
        there[i] = (1.f - std::fmin(1.f, outside(Q[i]) / 4.f)) * Smooth01((g - kSeatSunkNone) / (kSeatSunkFull - kSeatSunkNone));
        if (there[i] <= 0.f) continue;
        const float floorGap = std::fmin(g, lift > 0.f ? -kTipSoleRise : 0.f);   // never deeper than a seated sole, or than it is
        auto gapAt = [&](float c) { float p[3]; turned(Q[i], c, p); return gapOf(p); };
        if (gapAt(0.f) >= floorGap - 0.01f) continue;
        float lo = 0.f, hi = 1.f;
        for (int it = 0; it < 14; it++) { const float mid = 0.5f * (lo + hi); (gapAt(mid) < floorGap - 0.01f ? lo : hi) = mid; }
        asked = std::fmax(asked, hi * there[i]);
    }
    const float c = std::fmax(seated, asked * trust);   // trust: the deck is there to be touched now
    const float a1 = angle(c), a2 = lift > 0.f ? c * (lift - toeTilt) : 0.f;
    float P[3];
    for (int k = 0; k < 3; k++) P[k] = A[k] + (P1[k] - A[k]) * c;
    auto turn = [&](const float O[3], float deg, bool toes) {
        const Quat q = AxisAngle(L, deg);
        for (int i = 0; i < n; i++) {
            if (r.footSide[i] != s || (!toes && i != r.foot[s])) continue;
            float p[3] = {cs[i].px - O[0], cs[i].py - O[1], cs[i].pz - O[2]};
            QRotVec(q, p[0], p[1], p[2]);
            cs[i].px = O[0] + p[0]; cs[i].py = O[1] + p[1]; cs[i].pz = O[2] + p[2];
            SetQ(cs[i], QNorm(QMul(q, TrQ(cs[i]))));
        }
    };
    turn(P, a1, true);
    const float B2[3] = {cs[r.toe[s]].px, cs[r.toe[s]].py, cs[r.toe[s]].pz};
    turn(B2, a2, false);   // the foot alone about the ball: the toes bend
    if (lift > 0.f && c > 0.f) {
        // the seated heel-up's small drop (pelvis.h), only down to where it puts a seated tip: a sole already deeper stays
        const float full = TipHeelUpDrop(lift);
        float d = full * c;
        for (int i = 0; i < nq; i++) {
            if (there[i] <= 0.f) continue;
            float p[3];
            turned(Q[i], c, p);
            const float room = std::fmax(0.f, std::fmin(full, gapOf(p) + kTipSoleRise + full));
            d = std::fmin(d, full - (full - room) * there[i]);
        }
        for (int i = 0; i < n; i++) if (r.footSide[i] == s) { cs[i].px -= up[0] * d; cs[i].py -= up[1] * d; cs[i].pz -= up[2] * d; }
    }
    const float Fn[3] = {cs[r.foot[s]].px, cs[r.foot[s]].py, cs[r.foot[s]].pz};
    SolveLeg(cs, n, r, s, A, Fn);
}

// from this seat weight the lift goes over to the seated rule, entirely at 1 (no step where the two meet). The weight moves
// at most 1 / kSeatBlendS a second, so the way across takes 20 ms at least
constexpr float kLiftSeamFrom = 0.8f;

// one foot with the automatic seating (one: that side alone; w: its seat weight; gap, overDeck: the game's sole).
// liftAfter: the passes run without the heel / toe lift, put on the blended foot by LiftOnDeck
static bool PlaceAutoFoot(FTr* cs, int n, const PelvisRig& r, int s, BoardFeet one, float w, float gap, bool overDeck,
                          const BoardPose& board, FeetProbe* probe, SoleTilt tilt, bool liftAfter) {
    // 2026-12-09 (review): kept between calls (assign() reuses their room): no heap allocation per frame in the game's hook
    static thread_local std::vector<FTr> air, seat, top;
    bool done = false;
    float up[3];
    Axis(board.q, 2, up);
    const float rise = std::isfinite(one.rise[s]) ? std::max(kFootRiseMin, std::min(kFootRiseMax, one.rise[s])) : 0.f;
    float asked = std::isfinite(one.lift[s]) ? std::max(-kTipLiftMax, std::min(kHeelLiftMax, one.lift[s])) : 0.f;
    float lift = 0.f, anchor[3] = {0.f, 0.f, 0.f}, soleSide = 1.f;
    if (liftAfter && r.toe[s] >= 0) {
        const FTr &Fg = cs[r.foot[s]], &Kg = cs[r.calf[s]];
        float x[3];
        Axis(TrQ(Fg), 0, x);
        if (x[0] * (Kg.px - Fg.px) + x[1] * (Kg.py - Fg.py) + x[2] * (Kg.pz - Fg.pz) < 0.f) soleSide = -1.f;
        const SoleSignScope scope(soleSide);
        float sN[3];
        SoleNormal(Fg, Kg, sN);
        if (ShoeTipAnchor(cs, r, s, sN, anchor)) {
            lift = asked * (std::isfinite(one.on[s]) ? std::max(0.f, std::min(1.f, one.on[s])) : 1.f);
            one.lift[s] = 0.f;
            one.placed[s] = true;
        }
    }
    // in the air: moved from the game's foot, nothing holds it to the deck, the toes do not bend
    // 2026-12-09 (review: a foot the game holds off the deck, lowered by the rise, went through the deck): over the
    // deck, the rise goes down at most to the deck's surface (the gap of the game's sole)
    BoardFeet airF = one;
    if (overDeck && rise < 0.f) airF.rise[s] = std::max(rise, -std::max(0.f, gap));
    const Quat toeGame = r.toe[s] >= 0 ? QMul(QInv(TrQ(cs[r.foot[s]])), TrQ(cs[r.toe[s]])) : QIdent;
    air.assign(cs, cs + n);
    done = ApplyBoardFeetImpl(air.data(), n, r, airF, nullptr, nullptr, tilt, true, up) || done;
    float offDeck = 0.f, toeOff = 0.f;
    if (w > 0.f) {
        seat.assign(cs, cs + n);
        float past[2] = {0.f, 0.f}, toePast[2] = {0.f, 0.f};
        done = ApplyBoardFeetImpl(seat.data(), n, r, one, &board, probe, tilt, false, up, false, past, toePast) || done;   // (the air pass may have had nothing left to do)
        // off the deck (raised, or slid past its outline): the toes straighten, a lift / roll as in the air
        const float straight = 1.f - SeatWeight(std::fmax(rise, past[s]));
        if (straight > 0.f && (one.lift[s] != 0.f || one.roll[s] != 0.f)) {   // raised: its lift and roll as in the air
            top.assign(cs, cs + n);
            ApplyBoardFeetImpl(top.data(), n, r, one, &board, nullptr, tilt, false, up, true);   // (carried past the same way)
            BlendLegChain(seat.data(), seat.data(), top.data(), straight, r, s, n);
        }   // the toes as the game has them (each in the foot's frame)
        offDeck = straight;
        // 2026-12-11 (owner, Manual_RGS_regular: heel up on a foot slid off the side, the toes bent in the air): ball and
        // tip both past the outline: nothing to bend the toes on (a heel / toe lift only, in over 10 deg)
        toeOff = (1.f - SeatWeight(toePast[s])) * std::fmin(1.f, std::fabs(asked) / 10.f);
        const float toeStraight = std::fmax(straight, toeOff);
        if (toeStraight > 0.f && r.toe[s] >= 0) {   // the toe bone alone, as the snap bends it
            const int i = r.toe[s];
            const Quat qf = TrQ(seat[r.foot[s]]), qg = TrQ(cs[r.foot[s]]);
            const Quat lb = QMul(QInv(qf), TrQ(seat[i])), lg = QMul(QInv(qg), TrQ(cs[i]));
            SetQ(seat[i], QNorm(QMul(qf, QSlerp(lb, lg, toeStraight))));
        }
    }
    BlendLegChain(cs, air.data(), seat.data(), w, r, s, n);
    if (lift != 0.f) {
        const SoleSignScope scope(soleSide);
        LiftOnDeck(cs, n, r, s, lift, board, w * (1.f - offDeck), one.trust[s], anchor);
        if (toeOff > 0.f) {
            const Quat qf = TrQ(cs[r.foot[s]]);
            SetQ(cs[r.toe[s]], QNorm(QMul(qf, QSlerp(QMul(QInv(qf), TrQ(cs[r.toe[s]])), toeGame, toeOff))));
        }
    }
    return done;
}

bool ApplyBoardFeet(FTr* cs, int n, const PelvisRig& r, const BoardFeet& f, const BoardPose* board, FeetProbe* probe, SoleTilt tilt) {
    if (!board || !f.autoSeat) return ApplyBoardFeetImpl(cs, n, r, f, board, probe, tilt, false);
    if (!cs || !r.Ok() || (int)r.footSide.size() != n) return false;
    bool done = false;
    static thread_local std::vector<FTr> seated;
    for (int s = 0; s < 2; s++) {
        if (!f.Side(s)) continue;
        BoardFeet one = f;   // this side alone
        const int o = 1 - s;
        one.knee[o] = one.turn[o] = one.lift[o] = one.roll[o] = one.rise[o] = one.slide[o][0] = one.slide[o][1] = 0.f;
        one.placed[o] = false;
        one.autoSeat = false;
        // 2026-12-08 (owner: the foot jumped as it left the deck, the ring shook). Measured on the Manual recording: the
        // game holds that shoe heel up (16 deg, the ankle 6 cm over the seated one), so a blend between "seated" and
        // "the game's foot" driven by the user's rise crossed 6 cm in 3 cm of drag. Now:
        // - seated or not is the GAME's choice: the gap of the game's foot (slid only; never the rise, a turn, a heel /
        //   toe lift or a roll: those pivot on the sole and must not take a seated foot off);
        // - the rise lifts whichever pose straight along the deck's up, so it moves the foot 1:1;
        // - a seated foot raised off the deck straightens its toes over the same 2 -> 5 cm (no bend in the air).
        // seated or not: the game's own foot (review 2026-12-08: a slid foot measured here dived under the tilted deck,
        // then jumped 13 cm past its end; the slide is now the seated foot's own, carried past the outline)
        bool overDeck = false;
        const float gap = SoleGapImpl(cs, r, s, *board, &overDeck);
        const float w = f.seatW[s] >= 0.f ? std::min(1.f, f.seatW[s]) : SeatTarget(gap);   // 2026-12-09: smoothed by the caller
        const bool lifted = r.toe[s] >= 0 && std::isfinite(one.lift[s]) && std::fabs(one.lift[s]) >= 1e-3f;
        const float seam = lifted ? Smooth01((w - kLiftSeamFrom) / (1.f - kLiftSeamFrom)) : 1.f;   // 1: as it always was
        if (seam >= 1.f) done = PlaceAutoFoot(cs, n, r, s, one, w, gap, overDeck, *board, probe, tilt, false) || done;
        else if (seam <= 0.f) done = PlaceAutoFoot(cs, n, r, s, one, w, gap, overDeck, *board, probe, tilt, true) || done;
        else {
            seated.assign(cs, cs + n);
            done = PlaceAutoFoot(seated.data(), n, r, s, one, w, gap, overDeck, *board, probe, tilt, false) || done;
            done = PlaceAutoFoot(cs, n, r, s, one, w, gap, overDeck, *board, nullptr, tilt, true) || done;
            BlendLegChain(cs, cs, seated.data(), seam, r, s, n);
        }
    }
    return done;
}

BoardFeet MirrorBoardFeet(const FTr* cs, const PelvisRig& r, const BoardFeet& f) {
    BoardFeet m;
    float hip[3];
    if (!cs || !HipAxis(cs, r, hip)) return m;
    auto reflect = [&](float v[3]) { const float d = Dot3(v, hip); for (int k = 0; k < 3; k++) v[k] -= 2.f * d * hip[k]; };
    for (int s = 0; s < 2; s++) {
        const int o = 1 - s;
        m.knee[o] = f.knee[s];
        m.placed[o] = f.placed[s];
        m.on[o] = f.on[s];
        m.roll[o] = -f.roll[s];   // a mirror rolls the other way
        m.lift[o] = f.lift[s];   // a heel stays a heel
        m.rise[o] = f.rise[s];   // along the sole's normal: the same on the other foot
        m.snap = f.snap;
        m.autoSeat = f.autoSeat;
        float ax[3], ay[3], az[3], bx[3], by[3], bz[3];
        Axis(TrQ(cs[r.foot[s]]), 0, ax); Axis(TrQ(cs[r.foot[s]]), 1, ay); Axis(TrQ(cs[r.foot[s]]), 2, az);
        Axis(TrQ(cs[r.foot[o]]), 0, bx); Axis(TrQ(cs[r.foot[o]]), 1, by); Axis(TrQ(cs[r.foot[o]]), 2, bz);
        float v[3];
        for (int k = 0; k < 3; k++) v[k] = ay[k] * f.slide[s][0] + az[k] * f.slide[s][1];
        reflect(v);
        m.slide[o][0] = Dot3(v, by);
        m.slide[o][1] = Dot3(v, bz);
        reflect(ax);   // a mirror turns the other way round its (reflected) axis
        m.turn[o] = -f.turn[s] * (Dot3(ax, bx) < 0.f ? -1.f : 1.f);
    }
    return m;
}

float KneeOutToward(const FTr* cs, const PelvisRig& r, int s, const float target[3]) {
    const float nan = std::nanf("");
    if (!cs || !r.Ok() || s < 0 || s > 1) return nan;
    const FTr &T = cs[r.thigh[s]], &K = cs[r.calf[s]], &F = cs[r.foot[s]], &O = cs[r.thigh[1 - s]];
    const float H[3] = {T.px, T.py, T.pz};
    float u[3] = {F.px - H[0], F.py - H[1], F.pz - H[2]};
    const float d = Len3(u);
    if (d < 1.f) return nan;
    for (float& x : u) x /= d;
    float p[3] = {K.px - H[0], K.py - H[1], K.pz - H[2]}, q[3] = {target[0] - H[0], target[1] - H[1], target[2] - H[2]};
    const float pu = Dot3(p, u), qu = Dot3(q, u);
    for (int k = 0; k < 3; k++) { p[k] -= pu * u[k]; q[k] -= qu * u[k]; }
    if (Len3(p) < 1e-3f || Len3(q) < 1e-3f) return nan;
    const float c[3] = {p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]};
    const float ang = std::atan2(Dot3(c, u), Dot3(p, q)) * 57.29578f;   // from p to q about u
    const float out[3] = {H[0] - O.px, H[1] - O.py, H[2] - O.pz};
    const float t[3] = {u[1] * p[2] - u[2] * p[1], u[2] * p[0] - u[0] * p[2], u[0] * p[1] - u[1] * p[0]};
    const float sign = Dot3(t, out) < 0.f ? -1.f : 1.f;   // the same rule as ApplyKneeOut
    const float deg = ang * sign;
    return deg < -kKneeOutMax ? -kKneeOutMax : deg > kKneeOutMax ? kKneeOutMax : deg;
}

void FootSlideToward(const FTr* cs, const PelvisRig& r, int s, const float target[3], float out[2], const BoardPose* board, float minGain) {
    out[0] = out[1] = 0.f;
    if (!cs || !r.Ok() || s < 0 || s > 1) return;
    const FTr& F = cs[r.foot[s]];
    float a[3], b[3];   // what a slide of 1 along Y, and along Z, does (flattened on the deck)
    SlideVector(TrQ(F), board, 1.f, 0.f, a);
    SlideVector(TrQ(F), board, 0.f, 1.f, b);
    const float v[3] = {target[0] - F.px, target[1] - F.py, target[2] - F.pz};
    // least squares: the slide whose move is nearest v
    const float aa = Dot3(a, a), ab = Dot3(a, b), bb = Dot3(b, b), av = Dot3(a, v), bv = Dot3(b, v);
    // minGain (squared, 0 = off): a direction the two slides can hardly produce (the foot's own axes flattened on a deck leaned
    // against it: one of them may move the foot 0.11 cm per cm) is left out, so the foot follows the rest of the move. Off, this
    // is the plain least squares (a grind on its deck needs the weak direction). Used by EditorDoc::BoardSlideTo when a drag would leap
    const float mid = 0.5f * (aa + bb), half = std::sqrt(0.25f * (aa - bb) * (aa - bb) + ab * ab);
    float x[2] = {0.f, 0.f};
    if (minGain <= 0.f) {
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-6f) return;
        x[0] = (av * bb - bv * ab) / det; x[1] = (bv * aa - av * ab) / det;
    } else {
        for (int k = 0; k < 2; k++) {
            const float lam = k == 0 ? mid + half : mid - half;   // eigenvalue of [[aa, ab], [ab, bb]], largest first
            if (lam < minGain) continue;
            float e[2] = {k == 0 ? ab : lam - bb, k == 0 ? lam - aa : ab};   // its eigenvector
            float l = std::sqrt(e[0] * e[0] + e[1] * e[1]);
            if (l < 1e-9f) { e[0] = (k == 0) == (aa >= bb) ? 1.f : 0.f; e[1] = 1.f - e[0]; l = 1.f; }
            e[0] /= l; e[1] /= l;
            const float c = (e[0] * av + e[1] * bv) / lam;
            x[0] += c * e[0]; x[1] += c * e[1];
        }
    }
    for (int k = 0; k < 2; k++) out[k] = x[k] < -kFootSlideMax ? -kFootSlideMax : x[k] > kFootSlideMax ? kFootSlideMax : x[k];
}

void FootTurnAxis(const FTr* cs, const PelvisRig& r, int s, const BoardPose* board, float out[3]) {
    out[0] = 1.f; out[1] = out[2] = 0.f;
    if (!cs || !r.Ok() || s < 0 || s > 1) return;
    TurnAxis(TrQ(cs[r.foot[s]]), board, out);
}

void FootLiftUp(const FTr* cs, const PelvisRig& r, int s, const BoardPose* board, float out[3]) {
    out[0] = out[1] = 0.f; out[2] = 1.f;
    if (!cs || !r.Ok() || s < 0 || s > 1) return;
    if (board) { Axis(board->q, 2, out); return; }
    const FTr &F = cs[r.foot[s]], &K = cs[r.calf[s]];
    Axis(TrQ(F), 0, out);
    const float k[3] = {K.px - F.px, K.py - F.py, K.pz - F.pz};
    if (Dot3(out, k) < 0.f) for (int i = 0; i < 3; i++) out[i] = -out[i];
}

void FootTurnLiftOf(const FTr* cs, const PelvisRig& r, int s, Quat footQ, const BoardPose* board, float& turn, float& lift) {
    turn = lift = 0.f;
    if (!cs || !r.Ok() || s < 0 || s > 1) return;
    const Quat q0 = TrQ(cs[r.foot[s]]);
    float ax[3];
    TurnAxis(q0, board, ax);
    const Quat rel = QNorm(QMul(footQ, QInv(q0)));   // applied as lift * turn (the lift after the turn)
    const float v[3] = {rel.x, rel.y, rel.z};
    const float tw = Dot3(v, ax);
    const float tl = std::sqrt(tw * tw + rel.w * rel.w);
    if (tl < 1e-6f) return;
    const Quat qt = Quat{ax[0] * tw / tl, ax[1] * tw / tl, ax[2] * tw / tl, rel.w / tl};
    float deg = 2.f * std::atan2(tw, rel.w) * 57.29578f;
    while (deg > 180.f) deg -= 360.f;
    while (deg < -180.f) deg += 360.f;
    turn = deg < -kFootTurnMax ? -kFootTurnMax : deg > kFootTurnMax ? kFootTurnMax : deg;
    if (r.toe[s] < 0) return;
    // the lift's axis, as LiftFoot finds it: up x the foot's forward (after the turn)
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]], &K = cs[r.calf[s]];
    float up[3];
    if (board) Axis(board->q, 2, up);
    else {
        Axis(q0, 0, up);
        const float k[3] = {K.px - F.px, K.py - F.py, K.pz - F.pz};
        if (Dot3(up, k) < 0.f) for (float& x : up) x = -x;
    }
    float fwd[3] = {T.px - F.px, T.py - F.py, T.pz - F.pz};
    QRotVec(qt, fwd[0], fwd[1], fwd[2]);
    const float fu = Dot3(fwd, up);
    for (int k = 0; k < 3; k++) fwd[k] -= fu * up[k];
    const float L[3] = {up[1] * fwd[2] - up[2] * fwd[1], up[2] * fwd[0] - up[0] * fwd[2], up[0] * fwd[1] - up[1] * fwd[0]};
    const float ll = Len3(L);
    if (ll < 1e-4f) return;
    const Quat sw = QNorm(QMul(rel, QInv(qt)));
    const float sv[3] = {sw.x, sw.y, sw.z};
    float ld = 2.f * std::atan2(Dot3(sv, L) / ll, sw.w) * 57.29578f;
    while (ld > 180.f) ld -= 360.f;
    while (ld < -180.f) ld += 360.f;
    lift = ld < -kTipLiftMax ? -kTipLiftMax : ld > kHeelLiftMax ? kHeelLiftMax : ld;
}

float FootTurnOf(const FTr* cs, const PelvisRig& r, int s, Quat footQ, const BoardPose* board) {
    if (!cs || !r.Ok() || s < 0 || s > 1) return 0.f;
    const Quat q0 = TrQ(cs[r.foot[s]]);
    float ax[3];
    TurnAxis(q0, board, ax);
    const Quat d = QNorm(QMul(footQ, QInv(q0)));   // the change, in component space; its twist about the foot's X
    const float v[3] = {d.x, d.y, d.z};
    float deg = 2.f * std::atan2(Dot3(v, ax), d.w) * 57.29578f;
    while (deg > 180.f) deg -= 360.f;
    while (deg < -180.f) deg += 360.f;
    return deg < -kFootTurnMax ? -kFootTurnMax : deg > kFootTurnMax ? kFootTurnMax : deg;
}
