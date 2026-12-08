// 2026-12-08 (owner: "the knee turns over", "re-check every IK with the locks on and off"). BS Tail, snap off. Each handle
// pulled 1..30 cm along +-X, +-Y, +-Z (component space), one gesture from the start pose; the worst over the 6
// directions. Locked: Lock knee keeps the thigh's own turn to kLockTwistMax, a knee or elbow pulled with the foot / hand
// in place goes round its line at most kKneeSwivelMax / kElbowSwivelMax. Skipped without the recording.
#include "check.h"
#include "../src/board.h"
#include "../src/figure.h"
#include "../src/skeleton.h"
#include "../src/trick.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/ik.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace {
const std::string kDirK = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
std::string ReadK(const std::string& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
int BoneK(const EditorDoc& d, const char* n) { const auto& v = d.skeleton().names; for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float Dist(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
// direction the middle joint points: square to the root-end line
bool MidDir(const std::vector<FTr>& cs, int h, int k, int a, float o[3]) {
    float ax[3] = {cs[a].px - cs[h].px, cs[a].py - cs[h].py, cs[a].pz - cs[h].pz};
    const float l = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (l < 1e-3f) return false;
    for (float& x : ax) x /= l;
    float v[3] = {cs[k].px - cs[h].px, cs[k].py - cs[h].py, cs[k].pz - cs[h].pz};
    const float d = v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2];
    for (int i = 0; i < 3; i++) v[i] -= d * ax[i];
    const float lv = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (lv < 0.5f) return false;   // almost straight: no direction
    for (int i = 0; i < 3; i++) o[i] = v[i] / lv;
    return true;
}
float Ang(const float a[3], const float b[3]) { const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; return std::acos(std::fmax(-1.f, std::fmin(1.f, d))) * 57.29578f; }
float QAng(Quat a, Quat b) { const Quat d = QNorm(QMul(a, QInv(b))); return 2.f * std::acos(std::fmin(1.f, std::fabs(d.w))) * 57.29578f; }

struct Worst { float miss = 0, drift = 0, turn = 0, jump = 0, endMoved = 0, endTurn = 0; bool fail = false; };

// handle: the bone pulled; chain root / mid / end to measure
Worst Sweep(const char* label, const char* handle, const char* root, const char* mid, const char* end, bool lock, bool inPlace,
           bool keepOrient, float pelvis) {
    Worst w;
    for (int axis = 0; axis < 3; axis++) for (float dir : {-1.f, 1.f}) {
        EditorDoc d;
        FigureVariant v; v.state = ST_Grind; v.trick = "BS_Tail";
        const std::string skel = ReadK(kDirK + "_skeleton.json"), fig = ReadK(kDirK + "_figures/" + FigureKey(v) + ".json");
        std::string err;
        v.state = ST_Trick;   // 2026-12-08: free legs exist only in tricks and landings now (grind feet follow the game)
        if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return w;
        d.NewClip(v);
        SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
        const float t = d.HeldViewTime();
        d.SetFeetSnap(false, t);
        d.SetEditTime(t);
        if (pelvis != 0.f) { const float o[3] = {pelvis > 0.f ? 3.f : 0.f, 0.f, pelvis > 0.f ? -6.f : pelvis}; d.SetPendingPelvis(o); d.CommitKey(t); }
        d.lockKnee = lock;
        const int hb = BoneK(d, handle), r = BoneK(d, root), m = BoneK(d, mid), e = BoneK(d, end);
        std::vector<FTr> cs;
        d.ComponentPose(t, cs, false);
        const FTr h0 = cs[hb], e0 = cs[e];
        float md0[3];
        const bool haveDir = MidDir(cs, r, m, e, md0);
        float prev[3] = {md0[0], md0[1], md0[2]};
        d.IkBegin(hb, t);
        for (int i = 1; i <= 30; i++) {
            float target[3] = {h0.px, h0.py, h0.pz};
            target[axis] += dir * i;
            if (!d.IkMoveJoint(hb, target, inPlace, keepOrient, t)) { w.fail = true; break; }
            d.TakeKneeLimit();
            d.ComponentPose(t, cs, false);
            const float dx = cs[hb].px - target[0], dy = cs[hb].py - target[1], dz = cs[hb].pz - target[2];
            if (i <= 10) w.miss = std::fmax(w.miss, std::sqrt(dx * dx + dy * dy + dz * dz));   // within 10 cm: reachable
            const float mv[3] = {cs[hb].px - h0.px, cs[hb].py - h0.py, cs[hb].pz - h0.pz};
            float off = 0.f;
            for (int k = 0; k < 3; k++) if (k != axis) off += mv[k] * mv[k];
            w.drift = std::fmax(w.drift, std::sqrt(off));
            float md[3];
            if (haveDir && MidDir(cs, r, m, e, md)) {
                w.turn = std::fmax(w.turn, Ang(md0, md));
                w.jump = std::fmax(w.jump, Ang(prev, md));
                for (int k = 0; k < 3; k++) prev[k] = md[k];
            }
            if (hb != e) { w.endMoved = std::fmax(w.endMoved, Dist(cs[e], e0)); w.endTurn = std::fmax(w.endTurn, QAng(TrQ(cs[e]), TrQ(e0))); }
            else w.endTurn = std::fmax(w.endTurn, QAng(TrQ(cs[e]), TrQ(e0)));
        }
        d.IkEnd();
    }
    std::printf("IK %-6s lock %d inPlace %d keepOrient %d pelvis %+3.0f | miss %4.1f cm  off-axis %4.1f cm  joint turned %5.1f deg  biggest 1-cm jump %5.1f deg  end moved %4.1f cm  end turned %5.1f deg%s\n",
                label, lock, inPlace, keepOrient, pelvis, w.miss, w.drift, w.turn, w.jump, w.endMoved, w.endTurn, w.fail ? "  FAILED" : "");
    return w;
}
}

// owner, same day: with the pelvis lowered a lot the knee still turned over (measured: 59-69 deg in one cm of a foot
// pull at -25 cm); SolveLeg now takes the knee's side from the leg's own bend
TEST(ik_low_pelvis_never_turns_the_knee_over) {
    for (float pel : {-15.f, -25.f, -35.f}) for (bool lock : {false, true}) {
        const Worst w = Sweep("foot", "AMXX_L_Foot", "AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot", lock, false, false, pel);
        CHECK(!w.fail && w.jump < 5.f && w.turn < 40.f);
    }
    for (float pel : {-15.f, -25.f, -35.f}) {
        const Worst w = Sweep("knee", "AMXX_L_Calf", "AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot", false, true, false, pel);
        CHECK(!w.fail && w.jump < 8.f && w.endMoved < 0.1f);
    }
}
TEST(ik_pulls_never_turn_a_knee_or_elbow_over) {
    for (float pel : {0.f, 1.f}) for (bool lock : {false, true}) {
        const Worst w = Sweep("foot", "AMXX_L_Foot", "AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot", lock, false, false, pel);
        CHECK(!w.fail && w.turn < 30.f && w.jump < 5.f);
    }
    for (float pel : {0.f, 1.f}) {
        const Worst w = Sweep("knee", "AMXX_L_Calf", "AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot", false, true, false, pel);
        CHECK(!w.fail && w.turn < kKneeSwivelMax + 3.f && w.endMoved < 0.1f);
    }
    const Worst h = Sweep("hand", "AMXX_L_Hand", "AMXX_L_UpperArm", "AMXX_L_Forearm", "AMXX_L_Hand", false, false, false, false);
    CHECK(!h.fail && h.turn < 40.f && h.jump < 5.f);
    const Worst e = Sweep("elbow", "AMXX_L_Forearm", "AMXX_L_UpperArm", "AMXX_L_Forearm", "AMXX_L_Hand", false, true, false, false);
    CHECK(!e.fail && e.turn < kElbowSwivelMax + 3.f && e.endMoved < 0.1f);
}

// 2026-12-08 (owner chose: through the foot's slide): under a lowered pelvis the foot goes further than the unmoved hip's
// reach, the rest as a slide of the foot (saved in the clip, played after the pelvis); within reach nothing is slid
TEST(low_pelvis_foot_pull_goes_on_with_the_slide) {
    for (const float pel : {-20.f, 0.f}) {
        EditorDoc d;
        FigureVariant v; v.state = ST_Grind; v.trick = "BS_Tail";
        const std::string skel = ReadK(kDirK + "_skeleton.json"), fig = ReadK(kDirK + "_figures/" + FigureKey(v) + ".json");
        std::string err;
        v.state = ST_Trick;   // 2026-12-08: free legs exist only in tricks and landings now (grind feet follow the game)
        if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return;
        d.NewClip(v);
        SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
        const float t = d.HeldViewTime();
        d.SetFeetSnap(false, t);
        d.SetEditTime(t);
        if (pel != 0.f) { const float o[3] = {0.f, 0.f, pel}; d.SetPendingPelvis(o); d.CommitKey(t); }
        const int th = BoneK(d, "AMXX_L_Thigh"), ca = BoneK(d, "AMXX_L_Calf"), ft = BoneK(d, "AMXX_L_Foot");
        std::vector<FTr> cs;
        d.ComponentPose(t, cs, false);
        auto bend = [&](const std::vector<FTr>& p) {   // 0 = straight leg
            const float a[3] = {p[ca].px - p[th].px, p[ca].py - p[th].py, p[ca].pz - p[th].pz};
            const float b[3] = {p[ft].px - p[ca].px, p[ft].py - p[ca].py, p[ft].pz - p[ca].pz};
            const float la = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
            return std::acos(std::fmax(-1.f, std::fmin(1.f, (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb)))) * 57.29578f;
        };
        const float bend0 = bend(cs);
        const FTr f0 = cs[ft];
        // away from the hip, sideways and forward, as far as the shown leg reaches
        const float dir[3] = {f0.px - cs[th].px, f0.py - cs[th].py, 0.f};
        const float l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
        const float target[3] = {f0.px + dir[0] / l * 25.f, f0.py + dir[1] / l * 25.f, f0.pz};
        d.IkBegin(ft, t);
        for (int i = 1; i <= 25; i++) {
            const float k = i / 25.f;
            const float p[3] = {f0.px + (target[0] - f0.px) * k, f0.py + (target[1] - f0.py) * k, f0.pz};
            CHECK(d.IkMoveJoint(ft, p, false, false, t));
            d.TakeKneeLimit();
        }
        d.IkEnd();
        d.CommitKey(t);
        d.ComponentPose(t, cs, false);
        const float m = std::sqrt((cs[ft].px - target[0]) * (cs[ft].px - target[0]) + (cs[ft].py - target[1]) * (cs[ft].py - target[1]) +
                                  (cs[ft].pz - target[2]) * (cs[ft].pz - target[2]));
        const BoardFeet b = d.FeetAt(t);
        std::printf("pelvis %+.0f: foot pulled 25 cm away, misses by %.1f cm, knee bend %.0f -> %.0f deg, slide %.1f %.1f\n", pel, m, bend0,
                    bend(cs), b.slide[0][0], b.slide[0][1]);
        if (pel != 0.f) {
            CHECK(m < 3.f);
            CHECK(bend(cs) < bend0 - 10.f);   // the knee opens
            std::string e2;
            Clip back;
            CHECK(ParseClip(d.SaveText(e2), "c", back, e2) && EvalBoardFeet(back, t, true).Side(0));   // saved, played in game
        } else {
            CHECK(b.slide[0][0] == 0.f && b.slide[0][1] == 0.f);   // within reach: keys only
        }
    }
}

// review 2026-12-08: a knee pulled with the foot in place, its target taken all the way round the hip -> ankle line: the
// knee stays at its limit, it never flips to the other side between two mouse moves (the turn wrapped at 180 deg)
TEST(knee_taken_round_its_line_never_flips) {
    EditorDoc d;
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Tail";
    const std::string skel = ReadK(kDirK + "_skeleton.json"), fig = ReadK(kDirK + "_figures/" + FigureKey(v) + ".json");
    std::string err;
    v.state = ST_Trick;   // 2026-12-08: free legs exist only in tricks and landings now (grind feet follow the game)
    if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return;
    d.NewClip(v);
    SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    const float t = d.HeldViewTime();
    d.SetFeetSnap(false, t);
    d.SetEditTime(t);
    const int th = BoneK(d, "AMXX_L_Thigh"), ca = BoneK(d, "AMXX_L_Calf"), ft = BoneK(d, "AMXX_L_Foot");
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    float ax[3] = {cs[ft].px - cs[th].px, cs[ft].py - cs[th].py, cs[ft].pz - cs[th].pz};
    const float la = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    for (float& x : ax) x /= la;
    const float k0[3] = {cs[ca].px - cs[th].px, cs[ca].py - cs[th].py, cs[ca].pz - cs[th].pz};
    float md0[3], prev[3];
    CHECK(MidDir(cs, th, ca, ft, md0));
    for (int k = 0; k < 3; k++) prev[k] = md0[k];
    float turn = 0.f, jump = 0.f;
    for (float dir : {1.f, -1.f}) {
        d.IkBegin(ca, t);
        for (int i = 1; i <= 36; i++) {   // the knee point turned about the leg's line, 10 deg a step, a full turn
            const float a = dir * i * 10.f / 57.29578f, c = std::cos(a), s = std::sin(a);
            const float cr[3] = {ax[1] * k0[2] - ax[2] * k0[1], ax[2] * k0[0] - ax[0] * k0[2], ax[0] * k0[1] - ax[1] * k0[0]};
            const float dt = ax[0] * k0[0] + ax[1] * k0[1] + ax[2] * k0[2];
            float p[3];
            for (int k = 0; k < 3; k++) p[k] = (&cs[th].px)[k] + k0[k] * c + cr[k] * s + ax[k] * dt * (1.f - c);
            if (!d.IkMoveJoint(ca, p, true, false, t)) continue;
            std::vector<FTr> now;
            d.ComponentPose(t, now, false);
            float md[3];
            if (!MidDir(now, th, ca, ft, md)) continue;
            turn = std::fmax(turn, Ang(md0, md));
            jump = std::fmax(jump, Ang(prev, md));
            for (int k = 0; k < 3; k++) prev[k] = md[k];
        }
        d.IkEnd();
        d.DiscardPending();
        for (int k = 0; k < 3; k++) prev[k] = md0[k];
    }
    std::printf("knee taken round its line: turned at most %.1f deg, biggest step %.1f deg\n", turn, jump);
    CHECK(turn < kKneeSwivelMax + 3.f);
    CHECK(jump < 12.f);
}

// review 2026-12-08: with "Feet snap the board" on, a foot on the deck has no leg IK at all; a foot taken off the deck
// (Detach) has, and a pull out of reach under a lowered pelvis must not leave a slide on it (no effect while it is free,
// a jump once it is put back on the deck): it stops at the reach
TEST(low_pelvis_pull_leaves_no_slide_on_a_free_foot_with_the_snap_on) {
    EditorDoc d;
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Tail";
    const std::string skel = ReadK(kDirK + "_skeleton.json"), fig = ReadK(kDirK + "_figures/" + FigureKey(v) + ".json");
    std::string err;
    v.state = ST_Trick;   // 2026-12-08: free legs exist only in tricks and landings now (grind feet follow the game)
    if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return;
    d.NewClip(v);
    SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    d.SetFeetSnap(true, t);   // a trick reads off by default
    d.Detach(0, t);
    const BoardFeet b0 = d.FeetAt(t);
    if (b0.Side(0) || !b0.snap) { std::printf("BS Tail: left foot still on the deck or snap off, skipped\n"); return; }
    const float o[3] = {0.f, 0.f, -20.f};
    d.SetPendingPelvis(o);
    d.CommitKey(t);
    const int th = BoneK(d, "AMXX_L_Thigh"), ft = BoneK(d, "AMXX_L_Foot");
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    const FTr f0 = cs[ft];
    const float dir[3] = {f0.px - cs[th].px, f0.py - cs[th].py, 0.f};
    const float l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    d.IkBegin(ft, t);
    for (int i = 1; i <= 25; i++) {
        const float p[3] = {f0.px + dir[0] / l * i, f0.py + dir[1] / l * i, f0.pz};
        CHECK(d.IkMoveJoint(ft, p, false, false, t));
        d.TakeKneeLimit();
    }
    d.IkEnd();
    d.CommitKey(t);
    std::string e2;
    Clip back;
    CHECK(ParseClip(d.SaveText(e2), "c", back, e2));
    const BoardFeet b = EvalBoardFeet(back, t, true);
    std::printf("free foot, snap on, pelvis -20: slide %.1f %.1f\n", b.slide[0][0], b.slide[0][1]);
    CHECK(b.slide[0][0] == 0.f && b.slide[0][1] == 0.f);
}
