// P6 lot 2 (ideas from Skate Style's studio): pelvis offset (feet kept), the body follows the hand
#include "check.h"
#include "../src/clip.h"
#include "../src/pelvis.h"
#include "../src/player.h"
#include "../src/skeleton.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
#include <memory>

namespace {
int RIdx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float D(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
bool TestShoeTipAnchor(const std::vector<FTr>& cs, const PelvisRig& r, int s, float out[3]) {
    if (r.toe[s] < 0) return false;
    const FTr& f = cs[r.foot[s]], &t = cs[r.toe[s]], &k = cs[r.calf[s]];
    float up[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(f), up[0], up[1], up[2]);
    const float kv[3] = {k.px - f.px, k.py - f.py, k.pz - f.pz};
    if (up[0] * kv[0] + up[1] * kv[1] + up[2] * kv[2] < 0.f) for (float& x : up) x = -x;
    float fw[3] = {t.px - f.px, t.py - f.py, t.pz - f.pz};
    const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
    for (int i = 0; i < 3; i++) fw[i] -= fu * up[i];
    const float len = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    if (len < 1.f) return false;
    for (float& x : fw) x = x / len * 9.4f;
    QRotVec(QInv(TrQ(t)), fw[0], fw[1], fw[2]);
    for (int i = 0; i < 3; i++) out[i] = fw[i];
    return true;
}
// reference skeleton, both knees bent 40 degrees (so that the legs can fold)
std::vector<FTr> BentPose() {
    const auto par = RefParents();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    std::vector<Quat> lq(n, QIdent);
    lq[RIdx("AMXX_L_Calf")] = QFromRotatorDeg(0, 40, 0);
    lq[RIdx("AMXX_R_Calf")] = QFromRotatorDeg(0, 40, 0);
    std::vector<bool> dirty(n, true);
    std::unique_ptr<bool[]> dd(new bool[n]);
    for (int i = 0; i < n; i++) dd[i] = true;
    std::vector<FTr> cs(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    ToComponent(cs.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    return cs;
}
std::string SkelJson2() {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    return SkeletonToJson(s);
}
std::string FigJson2() {
    FigureRec r; r.figure = "NoseManual"; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(QIdent);
    }
    return FigureToJson(r);
}
} // namespace

TEST(lot2_clip_pelvis_roundtrip) {
    Clip c;
    c.name = "p"; c.states = ST_Manual; c.duration = 1.f;
    c.pelvis.push_back(PosKey{0.f, {0, 0, 0}, true});
    c.pelvis.push_back(PosKey{0.5f, {1.5f, -2.f, -10.f}, false});
    Clip back;
    std::string err;
    CHECK(ParseClip(ClipToJson(c), "p", back, err));   // a clip with only pelvis keys is valid
    CHECK(back.tracks.empty() && back.pelvis.size() == 2);
    if (back.pelvis.size() == 2) {
        CHECK_NEAR(back.pelvis[1].v[2], -10.0, 1e-5);
        CHECK_NEAR(back.pelvis[1].v[0], 1.5, 1e-5);
        CHECK(!back.pelvis[1].smooth && back.pelvis[0].smooth);
    }
    CHECK(ClipToJson(back) == ClipToJson(c));
    const std::string bad = "{\"format\":\"sanim\",\"version\":1,\"trigger\":{\"states\":[\"Manual\"]},\"play\":{\"duration\":1},"
                            "\"pelvis\":[{\"t\":0,\"offset\":[1,2]}]}";
    CHECK(!ParseClip(bad, "b", back, err) && err.find("pelvis") != std::string::npos);
    const std::string none = "{\"format\":\"sanim\",\"version\":1,\"trigger\":{\"states\":[\"Manual\"]},\"play\":{\"duration\":1}}";
    CHECK(!ParseClip(none, "n", back, err));   // still at least one track or one pelvis key
}

TEST(lot2_eval_pelvis) {
    std::vector<PosKey> k{{0.f, {0, 0, 0}, false}, {1.f, {0, 0, -10}, false}};
    float v[3];
    EvalPelvis(k, 0.5f, 1.f, false, v);
    CHECK_NEAR(v[2], -5.0, 1e-4);
    EvalPelvis(k, 2.f, 1.f, false, v);
    CHECK_NEAR(v[2], -10.0, 1e-4);
    EvalPelvis({}, 0.3f, 1.f, false, v);
    CHECK(v[0] == 0.f && v[1] == 0.f && v[2] == 0.f);
    // smooth: no stop at the middle key
    std::vector<PosKey> s{{0.f, {0, 0, 0}, true}, {0.5f, {0, 0, -5}, true}, {1.f, {0, 0, -10}, true}};
    float a[3], b[3];
    EvalPelvis(s, 0.49f, 1.f, false, a);
    EvalPelvis(s, 0.51f, 1.f, false, b);
    CHECK((a[2] - b[2]) / 0.02f > 6.f);
}

TEST(lot2_pelvis_offset_keeps_feet) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    CHECK(rig.Ok());
    const std::vector<FTr> base = BentPose();
    std::vector<FTr> cs = base;
    const float off[3] = {3.f, 2.f, -10.f};
    CHECK(ApplyPelvisOffset(cs.data(), n, rig, off));
    const int pel = rig.pelvis, head = RIdx("AMXX_Head"), toe = RIdx("AMXX_L_Toe0");
    CHECK_NEAR(cs[pel].pz, base[pel].pz - 10.f, 1e-3);
    CHECK_NEAR(cs[head].px, base[head].px + 3.f, 1e-3);   // the upper body moves with the pelvis
    for (int s = 0; s < 2; s++) {
        const int t = rig.thigh[s], c = rig.calf[s], f = rig.foot[s];
        CHECK_NEAR(D(cs[f], base[f]), 0.0, 0.01);                       // the foot stays
        CHECK(std::fabs(cs[f].qx - base[f].qx) + std::fabs(cs[f].qw - base[f].qw) < 1e-5f);   // and keeps its orientation
        CHECK_NEAR(D(cs[t], cs[c]), D(base[t], base[c]), 0.01);        // bone lengths kept
        CHECK_NEAR(D(cs[c], cs[f]), D(base[c], base[f]), 0.01);
        // the calf points at the foot (its child is where the bone says)
        const FTr& C = cs[c];
        const auto pos = RefPositions();
        float v[3] = {pos[f * 3], pos[f * 3 + 1], pos[f * 3 + 2]};
        QRotVec(TrQ(C), v[0], v[1], v[2]);
        CHECK_NEAR(C.px + v[0], cs[f].px, 0.02);
        CHECK_NEAR(C.pz + v[2], cs[f].pz, 0.02);
    }
    CHECK_NEAR(D(cs[toe], base[toe]), 0.0, 0.01);   // toes stay with the foot
    float axis[3];
    CHECK(HipAxis(cs.data(), rig, axis));
    float m[3] = {axis[0] * 4.f, axis[1] * 4.f, axis[2] * 4.f};
    MirrorOffset(axis, m);
    CHECK_NEAR(m[0], -axis[0] * 4.f, 1e-4);
}

TEST(lot2_player_pelvis_offset) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    pl->SetPelvisRig(BuildPelvisRig(names, par.data(), n));
    ClipSet set;
    Clip c;
    c.file = "pel"; c.name = "pel"; c.states = ST_Manual; c.duration = 1.f; c.loop = true; c.blendIn = 0.1f; c.mirror = false;
    c.pelvis.push_back(PosKey{0.f, {0, 0, -10}, true});
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.manual = true;
    const std::vector<FTr> base = BentPose();
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); }
    const int pel = RIdx("AMXX_Pelvis"), lf = RIdx("AMXX_L_Foot"), rf = RIdx("AMXX_R_Foot");
    CHECK_NEAR(cs[pel].pz, base[pel].pz - 10.f, 0.01);
    CHECK_NEAR(D(cs[lf], base[lf]), 0.0, 0.02);
    CHECK_NEAR(D(cs[rf], base[rf]), 0.0, 0.02);
    // no manual any more: the offset fades out
    gs.manual = false;
    for (int i = 0; i < 60; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); }
    CHECK_NEAR(cs[pel].pz, base[pel].pz, 0.01);
}

TEST(lot2_editor_pelvis_key) {
    EditorDoc d;
    d.autoStartKey = false;   // written before the start key rule (2026-11-25)
    std::string err;
    CHECK(d.LoadSkeleton(SkelJson2(), err));
    CHECK(d.LoadFigure(FigJson2(), err));
    d.NewClip(FIG_NoseManual);
    d.clip().hold = false;   // these tests are about keys over time (a new manual is a held pose since 2026-12-07)
    const int pel = d.PelvisBone();
    CHECK(pel == RIdx("AMXX_Pelvis"));
    std::vector<FTr> ghost, cs;
    d.ComponentPose(0.5f, ghost, true);
    d.Checkpoint("pelvis");
    const float v[3] = {0, 0, -8};
    CHECK(d.SetPendingPelvis(v) && d.HasPending());
    d.CommitKey(0.5f);
    CHECK(!d.HasPending() && d.clip().pelvis.size() == 1);
    d.ComponentPose(0.5f, cs, false);
    // 2026-11-25: this synthetic figure has straight horizontal legs, a pelvis move down would stretch them: it stays
    CHECK_NEAR(cs[pel].pz, ghost[pel].pz, 0.01);
    const int lf = RIdx("AMXX_L_Foot");
    CHECK_NEAR(D(cs[lf], ghost[lf]), 0.0, 0.5);   // straight legs in this figure: out of reach by a few mm
    CHECK(d.KeyTimes(pel).size() == 1 && d.KeyTimes(-1).size() == 1);
    bool row = false;
    for (auto& r : d.KeyRows(false)) if (r.primary == pel) row = true;
    CHECK(row);
    std::string text = d.SaveText(err);
    CHECK(!text.empty());   // a clip with only a pelvis key can be saved
    CHECK(d.MoveKeysBones({pel}, 0.5f, 0.7f) && d.clip().pelvis[0].t > 0.69f);
    CHECK(d.Undo() && d.clip().pelvis.empty());   // undo goes back before the key
    CHECK(d.Redo() && d.clip().pelvis.size() == 1);
    d.DeleteKeysAt(0.7f, pel);
    CHECK(d.clip().pelvis.empty());
}

TEST(lot2_body_follows_hand) {
    EditorDoc d;
    std::string err;
    CHECK(d.LoadSkeleton(SkelJson2(), err));
    CHECK(d.LoadFigure(FigJson2(), err));
    d.NewClip(FIG_NoseManual);
    d.clip().hold = false;   // these tests are about keys over time (a new manual is a held pose since 2026-12-07)
    const int hand = RIdx("AMXX_L_Hand"), up = RIdx("AMXX_L_UpperArm"), fore = RIdx("AMXX_L_Forearm"), clav = RIdx("AMXX_L_Clavicle");
    const int sp3 = RIdx("AMXX_Spine3");
    std::vector<FTr> cs;
    d.ComponentPose(0.f, cs, false, true);
    const float L = D(cs[up], cs[fore]) + D(cs[fore], cs[hand]);
    // a target in reach: the body does not move
    float dir[3] = {cs[hand].px - cs[up].px, cs[hand].py - cs[up].py, cs[hand].pz - cs[up].pz};
    const float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    for (float& x : dir) x /= dl;
    const float near[3] = {cs[up].px + dir[0] * L * 0.6f, cs[up].py + dir[1] * L * 0.6f, cs[up].pz + (dir[2] * L * 0.6f) + 5.f};
    d.IkBegin(hand, 0.f);
    CHECK(d.IkMoveHandBody(hand, near, true, 0.f));
    CHECK(!d.Pending(clav, nullptr) && !d.Pending(sp3, nullptr));
    // far: the clavicle and the spine turn, the hand gets closer than with the arm alone
    // forward reach (across the arm, like reaching for the board): the spine can bring the shoulder closer
    float side[3] = {dir[1], -dir[0], 0.f};
    const float sl = std::sqrt(side[0] * side[0] + side[1] * side[1]);
    if (sl > 1e-3f) { side[0] /= sl; side[1] /= sl; } else { side[0] = 1.f; side[1] = 0.f; }
    const float far[3] = {cs[up].px + side[0] * L * 1.25f, cs[up].py + side[1] * L * 1.25f, cs[up].pz - 10.f};
    CHECK(d.IkMoveHandBody(hand, far, true, 0.f));
    CHECK(d.Pending(clav, nullptr) && d.Pending(sp3, nullptr));
    d.ComponentPose(0.f, cs, false, true);
    const float withBody = std::sqrt((cs[hand].px - far[0]) * (cs[hand].px - far[0]) + (cs[hand].py - far[1]) * (cs[hand].py - far[1]) + (cs[hand].pz - far[2]) * (cs[hand].pz - far[2]));
    d.IkEnd();
    d.DiscardPending();
    d.IkBegin(hand, 0.f);
    CHECK(d.IkMoveHand(hand, far, 0.f, true, 0.f));
    d.ComponentPose(0.f, cs, false, true);
    const float armOnly = std::sqrt((cs[hand].px - far[0]) * (cs[hand].px - far[0]) + (cs[hand].py - far[1]) * (cs[hand].py - far[1]) + (cs[hand].pz - far[2]) * (cs[hand].pz - far[2]));
    CHECK(withBody < armOnly - 3.f);
    // back in reach during the same gesture: the body is given back
    d.IkEnd();
    d.DiscardPending();
    d.IkBegin(hand, 0.f);
    CHECK(d.IkMoveHandBody(hand, far, true, 0.f));
    CHECK(d.IkMoveHandBody(hand, near, true, 0.f));
    CHECK(!d.Pending(clav, nullptr) && !d.Pending(sp3, nullptr));
}

// v0.32: boardFeet, knee turned about the hip -> ankle line; the foot does not move
TEST(board_feet_knee_turn_keeps_the_foot) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    std::vector<FTr> cs = base;
    const float none[2] = {0.f, 0.f};
    CHECK(!ApplyKneeOut(cs.data(), rig, none));
    const float k[2] = {20.f, -20.f};
    CHECK(ApplyKneeOut(cs.data(), rig, k));
    const int toe = RIdx("AMXX_L_Toe0");
    for (int s = 0; s < 2; s++) {
        const int t = rig.thigh[s], c = rig.calf[s], f = rig.foot[s], o = rig.thigh[1 - s];
        CHECK_NEAR(D(cs[f], base[f]), 0.0, 1e-4);                                   // the foot stays...
        CHECK(std::fabs(cs[f].qx - base[f].qx) + std::fabs(cs[f].qw - base[f].qw) < 1e-6f);   // ...turned as it was
        CHECK_NEAR(D(cs[t], cs[c]), D(base[t], base[c]), 0.01);                    // lengths kept
        CHECK_NEAR(D(cs[c], cs[f]), D(base[c], base[f]), 0.01);
        CHECK(D(cs[c], base[c]) > 1.f);                                             // the knee moved
        const float far = D(cs[c], cs[o]) - D(base[c], base[o]);
        CHECK(s == 0 ? far > 0.5f : far < -0.5f);                                   // + away from the other leg, - toward it
        // the calf still points at the foot
        const auto pos = RefPositions();
        float v[3] = {pos[f * 3], pos[f * 3 + 1], pos[f * 3 + 2]};
        QRotVec(TrQ(cs[c]), v[0], v[1], v[2]);
        CHECK_NEAR(cs[c].px + v[0], cs[f].px, 0.02);
        CHECK_NEAR(cs[c].pz + v[2], cs[f].pz, 0.02);
    }
    CHECK_NEAR(D(cs[toe], base[toe]), 0.0, 1e-4);
}

TEST(board_feet_player_and_mirror) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.1f;
    c.boardFeet.knee[0] = 25.f;   // left knee only, no track at all
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.grind = true;
    const std::vector<FTr> base = BentPose();
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); pl->PostApply(cs.data(), n); }
    const int lk = rig.calf[0], rk = rig.calf[1], lf = rig.foot[0];
    CHECK(D(cs[lk], base[lk]) > 1.f);
    CHECK_NEAR(D(cs[rk], base[rk]), 0.0, 1e-3);
    CHECK_NEAR(D(cs[lf], base[lf]), 0.0, 0.02);
    // the same clip played mirrored (goofy skater): the right knee turns
    gs.goofy = true;
    for (int i = 0; i < 120; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); pl->PostApply(cs.data(), n); }
    CHECK(D(cs[rk], base[rk]) > 1.f);
    CHECK_NEAR(D(cs[lk], base[lk]), 0.0, 1e-3);
}

// 2026-12-05 (review): out of a grind the placed legs are blended with the game's by the layers' weight; the blend keeps
// the bone lengths (a lerp of the component positions shortened the shin about 1 cm halfway through)
TEST(board_feet_blend_out_of_the_grind_keeps_the_leg_lengths) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 1.f;
    c.boardFeet.slide[0][0] = 15.f; c.boardFeet.turn[0] = 40.f; c.boardFeet.knee[0] = 15.f;
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.grind = true;   // 20 frames in the grind (the layer a third of the way in), then out of it: the blend-out
    const std::vector<FTr> base = BentPose();
    const int lt = rig.thigh[0], lk = rig.calf[0], lf = rig.foot[0];
    std::vector<FTr> cs;
    float worst = 0.f, moved = 0.f, jump = 0.f, prev[3] = {0.f, 0.f, 0.f}, d19 = 0.f, d20 = 0.f;
    for (int i = 0; i < 60; i++) {
        gs.grind = i < 20;
        cs = base;
        pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
        pl->PostApply(cs.data(), n);
        worst = std::fmax(worst, std::fabs(D(cs[lt], cs[lk]) - D(base[lt], base[lk])));
        worst = std::fmax(worst, std::fabs(D(cs[lk], cs[lf]) - D(base[lk], base[lf])));
        moved = std::fmax(moved, D(cs[lf], base[lf]));
        if (i == 20) jump = std::sqrt((cs[lf].px - prev[0]) * (cs[lf].px - prev[0]) + (cs[lf].py - prev[1]) * (cs[lf].py - prev[1]) + (cs[lf].pz - prev[2]) * (cs[lf].pz - prev[2]));
        if (i == 19) d19 = D(cs[lf], base[lf]);
        if (i == 20) d20 = D(cs[lf], base[lf]);
        prev[0] = cs[lf].px; prev[1] = cs[lf].py; prev[2] = cs[lf].pz;
    }
    std::printf("board feet blend: foot moved %.2f cm, worst leg bone length change %.4f cm, step at the grind's end %.2f cm\n", moved, worst, jump);
    CHECK(moved > 0.5f);      // the blend is under way (not a still pose)
    CHECK(worst < 0.01f);     // thigh and shin keep their lengths at every weight
    // out of the grind the foot goes back toward the game's at once (before: the full values blended by the weight first
    // pushed it further out)
    CHECK(d20 < d19);
    CHECK(jump < 1.f);   // the old rule stepped 1.72 cm outward first
    CHECK_NEAR(D(cs[rig.foot[1]], base[rig.foot[1]]), 0.0, 1e-3);   // the other leg is untouched
}

// 2026-12-05 (owner: the move from the game's feet to ours at the grind's start was not smooth): the snap onto the deck
// comes in with the layer's blend-in (it was applied in full from the first frame: the sole jumped onto the deck)
TEST(board_feet_snap_comes_in_with_the_grind_blend_in) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.5f;
    c.boardFeet.slide[0][0] = 2.f;   // a small slide: the foot is placed, so snapped
    set.clips.push_back(c);
    set.generation = 1;
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lt = rig.toe[0];
    GameState gs{};
    gs.grind = true;
    gs.boardOk = true;
    gs.board.p[0] = base[lt].px; gs.board.p[1] = base[lt].py;
    gs.board.p[2] = base[lt].pz - kDeckTopOverFlipper - 1.f;   // the game's ball 1 cm over the deck's surface
    std::vector<FTr> cs;
    float first = 0.f, worstStep = 0.f, prev[3] = {base[lf].px, base[lf].py, base[lf].pz};
    for (int i = 0; i < 90; i++) {
        cs = base;
        pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
        pl->PostApply(cs.data(), n);
        const float st = std::sqrt((cs[lf].px - prev[0]) * (cs[lf].px - prev[0]) + (cs[lf].py - prev[1]) * (cs[lf].py - prev[1]) + (cs[lf].pz - prev[2]) * (cs[lf].pz - prev[2]));
        if (i == 0) first = st;
        worstStep = std::fmax(worstStep, st);
        prev[0] = cs[lf].px; prev[1] = cs[lf].py; prev[2] = cs[lf].pz;
    }
    const float gap = cs[lt].pz - gs.board.p[2] - kDeckTopOverFlipper - kSoleOverDeck;   // 2026-12-07: the soles kSoleOverDeck over the surface
    std::printf("board feet blend-in: first frame %.3f cm, worst step %.3f cm, ball over the deck at full weight %.2f cm\n", first, worstStep, gap);
    CHECK(first < 0.05f);           // no jump onto the deck on the first frame (before: about 1 cm)
    CHECK(worstStep < 0.25f);       // a smooth move over the blend-in
    CHECK_NEAR(gap, 0.0, 0.15);     // then in contact with the deck
}

// 2026-12-05 (owner: BS Boardslide, quick ollie, BS Feeble on the same rail: between the ollie and the feeble the feet
// went through the board; any double grind can do it). Grind, then 0.5 s in the air (the body and the board popped 10
// cm up together, the board pitched 20 deg, or flipping 360 deg about its length), then a grind again. Every frame the
// ball stays on or over the VISIBLE board (the game's feet are on it), and the feet do not step at the state changes.
TEST(board_feet_grind_ollie_grind_stays_on_the_board) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    const int lf = rig.foot[0], lt = rig.toe[0], lk = rig.calf[0];
    // the test pose turned so that the left sole lies flat on a level board: its normal (toward the knee) = Z, its
    // forward = X (BentPose's leg is horizontal, its sole stands on edge: a tilted deck then turns it over)
    std::vector<FTr> base = BentPose();
    {
        float n0[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
        const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
        if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
        float fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
        const float fu = fw[0] * n0[0] + fw[1] * n0[1] + fw[2] * n0[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * n0[k];
        const float fl = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        for (float& x : fw) x /= fl;
        const float lat[3] = {n0[1] * fw[2] - n0[2] * fw[1], n0[2] * fw[0] - n0[0] * fw[2], n0[0] * fw[1] - n0[1] * fw[0]};
        const float m[3][3] = {{fw[0], fw[1], fw[2]}, {lat[0], lat[1], lat[2]}, {n0[0], n0[1], n0[2]}};   // rows: v -> (v.fw, v.lat, v.n0)
        const float tr = m[0][0] + m[1][1] + m[2][2];
        Quat q;
        if (tr > 0.f) { const float s2 = std::sqrt(tr + 1.f) * 2.f; q = Quat{(m[2][1] - m[1][2]) / s2, (m[0][2] - m[2][0]) / s2, (m[1][0] - m[0][1]) / s2, 0.25f * s2}; }
        else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s2 = std::sqrt(1.f + m[0][0] - m[1][1] - m[2][2]) * 2.f; q = Quat{0.25f * s2, (m[0][1] + m[1][0]) / s2, (m[0][2] + m[2][0]) / s2, (m[2][1] - m[1][2]) / s2}; }
        else if (m[1][1] > m[2][2]) { const float s2 = std::sqrt(1.f + m[1][1] - m[0][0] - m[2][2]) * 2.f; q = Quat{(m[0][1] + m[1][0]) / s2, 0.25f * s2, (m[1][2] + m[2][1]) / s2, (m[0][2] - m[2][0]) / s2}; }
        else { const float s2 = std::sqrt(1.f + m[2][2] - m[0][0] - m[1][1]) * 2.f; q = Quat{(m[0][2] + m[2][0]) / s2, (m[1][2] + m[2][1]) / s2, 0.25f * s2, (m[1][0] - m[0][1]) / s2}; }
        q = QNorm(q);
        for (auto& t : base) {
            float v[3] = {t.px, t.py, t.pz};
            QRotVec(q, v[0], v[1], v[2]);
            t.px = v[0]; t.py = v[1]; t.pz = v[2];
            const Quat r = QNorm(QMul(q, TrQ(t)));
            t.qx = r.x; t.qy = r.y; t.qz = r.z; t.qw = r.w;
        }
        float chk[3] = {1.f, 0.f, 0.f};   // the sole's normal now: +-Z
        QRotVec(TrQ(base[lf]), chk[0], chk[1], chk[2]);
        CHECK(std::fabs(chk[2]) > 0.999f);
    }
    BoardPose rail;   // the deck on the rail, the game's ball 1 cm over its surface
    rail.p[0] = base[lt].px; rail.p[1] = base[lt].py; rail.p[2] = base[lt].pz - kDeckTopOverFlipper - 1.f;
    // a rigid move of the pose and its board: turned by q about c, then raised by up cm
    auto moved = [&](const std::vector<FTr>& in, const BoardPose& b0, Quat q, float up, std::vector<FTr>& out, BoardPose& b) {
        const float c[3] = {b0.p[0], b0.p[1], b0.p[2]};
        out = in;
        for (auto& t : out) {
            float v[3] = {t.px - c[0], t.py - c[1], t.pz - c[2]};
            QRotVec(q, v[0], v[1], v[2]);
            t.px = c[0] + v[0]; t.py = c[1] + v[1]; t.pz = c[2] + v[2] + up;
            const Quat r = QNorm(QMul(q, TrQ(t)));
            t.qx = r.x; t.qy = r.y; t.qz = r.z; t.qw = r.w;
        }
        b = b0;
        b.q = QNorm(QMul(q, b0.q));
        b.p[2] += up;
    };
    auto gapOn = [&](const BoardPose& b, const FTr& t) {
        float dx[3] = {1.f, 0.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
        QRotVec(b.q, dx[0], dx[1], dx[2]);
        QRotVec(b.q, up[0], up[1], up[2]);
        const float d[3] = {t.px - b.p[0], t.py - b.p[1], t.pz - b.p[2]};
        const float x = d[0] * dx[0] + d[1] * dx[1] + d[2] * dx[2];
        return d[0] * up[0] + d[1] * up[1] + d[2] * up[2] - kDeckTopOverFlipper - DeckKick(x);
    };
    for (int flip = 0; flip < 2; flip++) {
        auto pl = std::make_unique<Player>();
        pl->SetRig(par.data(), n, RefMirror());
        pl->SetRefPositions(RefPositions());
        std::vector<bool> isLeg(n);
        for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
        pl->SetLegBones(isLeg);
        pl->SetPelvisRig(rig);
        ClipSet set;
        Clip c;
        c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.2f;
        c.boardFeet.slide[0][0] = 4.f; c.boardFeet.turn[0] = 20.f;
        set.clips.push_back(c);
        set.generation = 1;
        float worstAir = 1e9f, worstGrind = 1e9f, worstStep = 0.f, prevOff[3] = {0.f, 0.f, 0.f};
        for (int i = 0; i < 110; i++) {
            const bool air = i >= 40 && i < 70;
            GameState gs{};
            gs.grind = !air;
            gs.boardOk = true;
            std::vector<FTr> game;
            BoardPose deck;
            if (!air) { game = base; deck = rail; }
            else {
                const float k = (float)(i - 40) / 29.f, h = 10.f * std::sin(3.14159265f * k);   // up and down again
                const float a = flip ? 6.2831853f * k : 0.349f * std::sin(3.14159265f * k);      // 360 about X, or a 20 deg pitch
                const Quat q = flip ? Quat{std::sin(0.5f * a), 0.f, 0.f, std::cos(0.5f * a)} : Quat{0.f, std::sin(0.5f * a), 0.f, std::cos(0.5f * a)};
                moved(base, rail, flip ? QIdent : q, h, game, deck);   // the feet ride the board (a flip: the board turns alone)
                if (flip) deck.q = QNorm(QMul(q, deck.q));
            }
            gs.board = deck;
            std::vector<FTr> cs = game;
            pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
            pl->PostApply(cs.data(), n);
            const float off[3] = {cs[lf].px - game[lf].px, cs[lf].py - game[lf].py, cs[lf].pz - game[lf].pz};   // ours against the game's
            if (i > 0) {
                const float d[3] = {off[0] - prevOff[0], off[1] - prevOff[1], off[2] - prevOff[2]};
                worstStep = std::fmax(worstStep, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
            }
            for (int k = 0; k < 3; k++) prevOff[k] = off[k];
            if (air && !flip) worstAir = std::fmin(worstAir, gapOn(deck, cs[lt]));
            if (!air && i > 5) worstGrind = std::fmin(worstGrind, gapOn(deck, cs[lt]));
        }
        std::printf("grind, %s, grind: ball over the visible board, lowest in the air %.2f cm, in the grinds %.2f cm; worst step against the game's foot %.2f cm\n",
                    flip ? "flip" : "ollie", flip ? 0.f : worstAir, worstGrind, worstStep);
        if (!flip) CHECK(worstAir > -0.2f);   // never into the board it rides
        CHECK(worstGrind > -0.2f);
        CHECK(worstStep < 1.f);               // no jump when the grind ends or starts again
    }
}

// v0.32 step 2: slide and turn the foot in the sole's plane; the editor's handles find the values back
TEST(board_feet_slide_turn_and_handles) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], rf = rig.foot[1], toe = RIdx("AMXX_L_Toe0");
    auto axis = [](const FTr& t, int i, float o[3]) { o[0] = i == 0; o[1] = i == 1; o[2] = i == 2; QRotVec(TrQ(t), o[0], o[1], o[2]); };
    float ax[3], ay[3], az[3];
    axis(base[lf], 0, ax); axis(base[lf], 1, ay); axis(base[lf], 2, az);
    BoardFeet f;
    f.slide[0][0] = 4.f; f.slide[0][1] = -3.f; f.turn[0] = 25.f;
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f));
    // the ankle moved by the slide, in the sole's plane (nothing along the foot's X, the sole's up)
    const float d[3] = {cs[lf].px - base[lf].px, cs[lf].py - base[lf].py, cs[lf].pz - base[lf].pz};
    CHECK_NEAR(d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2], 0.0, 0.02);
    CHECK_NEAR(d[0] * ay[0] + d[1] * ay[1] + d[2] * ay[2], 4.0, 0.02);
    CHECK_NEAR(d[0] * az[0] + d[1] * az[1] + d[2] * az[2], -3.0, 0.02);
    // turned about its own X only: the sole's up is unchanged
    float nx[3];
    axis(cs[lf], 0, nx);
    CHECK_NEAR(nx[0] * ax[0] + nx[1] * ax[1] + nx[2] * ax[2], 1.0, 1e-4);
    CHECK_NEAR(D(cs[toe], cs[lf]), D(base[toe], base[lf]), 0.01);   // the toes come along
    CHECK_NEAR(D(cs[rig.thigh[0]], cs[rig.calf[0]]), D(base[rig.thigh[0]], base[rig.calf[0]]), 0.01);
    CHECK_NEAR(D(cs[rig.calf[0]], cs[lf]), D(base[rig.calf[0]], base[lf]), 0.01);
    CHECK_NEAR(D(cs[rf], base[rf]), 0.0, 1e-4);   // the other foot is untouched
    // the handles, measured on the base pose
    const float target[3] = {cs[lf].px, cs[lf].py, cs[lf].pz};
    float sl[2];
    FootSlideToward(base.data(), rig, 0, target, sl);
    CHECK_NEAR(sl[0], 4.0, 0.02);
    CHECK_NEAR(sl[1], -3.0, 0.02);
    CHECK_NEAR(FootTurnOf(base.data(), rig, 0, TrQ(cs[lf])), 25.0, 0.05);
    // knee handle: ApplyKneeOut(KneeOutToward(the knee of a turned pose)) puts the knee there again
    std::vector<FTr> kn = base;
    const float k[2] = {-18.f, 0.f};
    ApplyKneeOut(kn.data(), rig, k);
    const float kt[3] = {kn[rig.calf[0]].px, kn[rig.calf[0]].py, kn[rig.calf[0]].pz};
    CHECK_NEAR(KneeOutToward(base.data(), rig, 0, kt), -18.0, 0.05);
    // mirroring twice gives the same values back, the knee goes to the other leg
    BoardFeet g; g.knee[0] = 12.f; g.slide[0][0] = 2.f; g.slide[0][1] = 5.f; g.turn[0] = -30.f;
    const BoardFeet m = MirrorBoardFeet(base.data(), rig, g);
    CHECK(m.knee[1] == 12.f && m.knee[0] == 0.f && !m.Side(0));
    const BoardFeet back = MirrorBoardFeet(base.data(), rig, m);
    CHECK_NEAR(back.slide[0][0], 2.0, 0.05);
    CHECK_NEAR(back.slide[0][1], 5.0, 0.05);
    CHECK_NEAR(back.turn[0], -30.0, 1e-3);
}

// v0.32 (owner: a slid foot rose off the board, and could leave it): with the deck known, the slide stays in the
// deck's plane and on the deck, and the turn is about the deck's up
TEST(board_feet_stay_on_the_deck) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0];
    BoardPose deck;   // a deck under the left foot, tilted 12 deg against the game's sole and turned 30 deg about it
    {   // 2026-12-05: was QFromRotatorDeg(12, 30, 0), about 100 deg off the sole: no grind puts a foot so (the snap now
        // lays the sole on the deck's surface, see board_feet_follow_the_local_surface)
        const int lk = rig.calf[0];
        const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
        float n0[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
        if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
        const float c[3] = {-n0[1], n0[0], 0.f};
        const Quat qUp = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});   // the deck's up = the sole's up
        auto aa = [](const float a[3], float deg) { const float h = deg * 0.5f / 57.29578f; return Quat{a[0] * std::sin(h), a[1] * std::sin(h), a[2] * std::sin(h), std::cos(h)}; };
        const float tiltAxis[3] = {0.6f, 0.8f, 0.f};   // some axis across the sole
        float ta[3] = {tiltAxis[0], tiltAxis[1], tiltAxis[2]};
        QRotVec(qUp, ta[0], ta[1], ta[2]);
        deck.q = QNorm(QMul(aa(ta, 12.f), QMul(aa(n0, 30.f), qUp)));
        float u[3] = {0.f, 0.f, 1.f};
        QRotVec(deck.q, u[0], u[1], u[2]);
        for (int k = 0; k < 3; k++) deck.p[k] = (&base[lf].px)[k] - u[k] * 18.f;   // the game's ball 3 cm over the top
    }
    auto axis = [](Quat q, int i, float o[3]) { o[0] = i == 0; o[1] = i == 1; o[2] = i == 2; QRotVec(q, o[0], o[1], o[2]); };
    float up[3], dx[3], dy[3];
    axis(deck.q, 2, up); axis(deck.q, 0, dx); axis(deck.q, 1, dy);
    auto rel = [&](const FTr& t, const float a[3]) { return (t.px - deck.p[0]) * a[0] + (t.py - deck.p[1]) * a[1] + (t.pz - deck.p[2]) * a[2]; };
    BoardFeet f;
    f.slide[0][0] = 8.f; f.slide[0][1] = 6.f; f.turn[0] = 30.f;
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
    {   // snapped: the heel (under the ankle, at the toe bone's level) on the deck's surface (2026-12-05: contact, no gap)
        const float h = rel(cs[lf], up) - rel(cs[rig.toe[0]], up), x = rel(cs[lf], dx);
        CHECK_NEAR(rel(cs[lf], up) - h - kDeckTopOverFlipper - kSoleOverDeck - DeckKick(x), 0.0, 0.15);
    }
    float fx0[3], fx1[3];
    axis(TrQ(base[lf]), 0, fx0); axis(TrQ(cs[lf]), 0, fx1);
    // 2026-12-05 (owner: keep the foot's orientation the clip gives): the sole keeps its own SIDEWAYS tilt (12 deg off the
    // deck here; the flat part: no change of slope); its pitch follows the deck (heel, ball and tip set on it)
    CHECK(std::fabs(fx0[0] * up[0] + fx0[1] * up[1] + fx0[2] * up[2]) < 0.985f);
    (void)fx1;
    auto roll = [&](const std::vector<FTr>& p) {   // the sole normal about the shoe's forward, against the deck's up
        float sN[3];
        axis(TrQ(p[lf]), 0, sN);
        const int lk = rig.calf[0], lt = rig.toe[0];
        const float kv[3] = {p[lk].px - p[lf].px, p[lk].py - p[lf].py, p[lk].pz - p[lf].pz};
        if (sN[0] * kv[0] + sN[1] * kv[1] + sN[2] * kv[2] < 0.f) for (float& x : sN) x = -x;
        float fw[3] = {p[lt].px - p[lf].px, p[lt].py - p[lf].py, p[lt].pz - p[lf].pz};
        const float fs = fw[0] * sN[0] + fw[1] * sN[1] + fw[2] * sN[2];
        for (int k = 0; k < 3; k++) fw[k] -= fs * sN[k];
        const float lw = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        for (float& x : fw) x /= lw;
        float nn[3] = {up[0], up[1], up[2]};
        const float nf = nn[0] * fw[0] + nn[1] * fw[1] + nn[2] * fw[2];
        for (int k = 0; k < 3; k++) nn[k] -= nf * fw[k];
        const float c[3] = {sN[1] * nn[2] - sN[2] * nn[1], sN[2] * nn[0] - sN[0] * nn[2], sN[0] * nn[1] - sN[1] * nn[0]};
        return std::atan2(c[0] * fw[0] + c[1] * fw[1] + c[2] * fw[2], sN[0] * nn[0] + sN[1] * nn[1] + sN[2] * nn[2]) * 57.29578f;
    };
    CHECK(std::fabs(roll(base)) > 2.f);   // the setup does tilt it sideways
    CHECK_NEAR(roll(cs), roll(base), 1.0);   // same sideways tilt
    {   // SoleTilt::FlatOnDeck (offline comparison only): laid flat on the deck
        std::vector<FTr> st = base;
        CHECK(ApplyBoardFeet(st.data(), n, rig, f, &deck, nullptr, SoleTilt::FlatOnDeck));
        std::printf("board: stay on the deck, game's sideways tilt %.2f deg, kept %.2f, FlatOnDeck %.2f\n", roll(base), roll(cs), roll(st));
        CHECK(std::fabs(roll(st)) < 0.5f);
    }
    float sl[2];
    const float target[3] = {cs[lf].px, cs[lf].py, cs[lf].pz};
    FootSlideToward(base.data(), rig, 0, target, sl, &deck);
    std::vector<FTr> again;
    BoardFeet g; g.turn[0] = 30.f;
    // 2026-12-05: the snap's roll moves the ankle off the plain slide; the editor's handle (EditorDoc::BoardFootTo)
    // corrects the slide on the ankle as it lands, the same way as here
    for (int it = 0; it < 4; it++) {
        g.slide[0][0] = sl[0]; g.slide[0][1] = sl[1];
        again = base;
        ApplyBoardFeet(again.data(), n, rig, g, &deck);
        const float aim[3] = {base[lf].px + target[0] - again[lf].px, base[lf].py + target[1] - again[lf].py, base[lf].pz + target[2] - again[lf].pz};
        float d[2];
        FootSlideToward(base.data(), rig, 0, aim, d, &deck);
        sl[0] += d[0]; sl[1] += d[1];
    }
    CHECK_NEAR(D(again[lf], cs[lf]), 0.0, 0.05);   // the handle finds a slide that lands there
    CHECK_NEAR(FootTurnOf(base.data(), rig, 0, TrQ(cs[lf]), &deck), 30.0, 1.0);   // the snap (sole set on a deck 12 deg off it) shifts the measure a little
    // a big slide stops at the deck's edge
    BoardFeet big; big.slide[0][0] = 30.f; big.slide[0][1] = 30.f;
    std::vector<FTr> far = base;
    ApplyBoardFeet(far.data(), n, rig, big, &deck);
    CHECK(std::fabs(rel(far[lf], dx)) <= kDeckFootHalfLength + 0.05f);
    CHECK(std::fabs(rel(far[lf], dy)) <= kDeckFootHalfWidth + 0.05f);
}

// v0.32 (owner: the foot still left the board in game): another mod changes the pose between our two passes
// (ExpandedTricks in grinds). The feet are applied by the post pass, on that final pose.
TEST(board_feet_applied_on_the_final_pose) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.05f; c.mirror = false;
    c.boardFeet.knee[0] = 20.f;
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.grind = true;
    const std::vector<FTr> base = BentPose();
    std::vector<FTr> other = base;   // what "another mod" makes of the pose: the body 6 cm lower, the feet kept
    const float off[3] = {0.f, 0.f, -6.f};
    ApplyPelvisOffset(other.data(), n, rig, off);
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) {
        cs = base;
        pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
        cs = other;                   // the other mod rewrites the pose
        pl->PostApply(cs.data(), n);
    }
    const int lf = rig.foot[0], lk = rig.calf[0];
    CHECK_NEAR(D(cs[lf], other[lf]), 0.0, 0.01);   // the foot is where the final pose had it
    CHECK(D(cs[lk], other[lk]) > 1.f);             // and the knee turned there
    CHECK_NEAR(D(cs[rig.thigh[0]], other[rig.thigh[0]]), 0.0, 0.01);
}

// v0.32 step 3: heel lift (the toes bend and stay flat) and tip lift (the foot pivots on the heel)
TEST(board_feet_heel_and_tip_lift) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    CHECK(rig.toe[0] >= 0 && rig.toe[1] >= 0);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lt = rig.toe[0], lk = rig.calf[0];
    float up[3] = {1.f, 0.f, 0.f};   // as LiftFoot without a deck: the foot's X, toward the knee
    QRotVec(TrQ(base[lf]), up[0], up[1], up[2]);
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    if (up[0] * kv[0] + up[1] * kv[1] + up[2] * kv[2] < 0.f) for (float& x : up) x = -x;
    auto h = [&](const FTr& t) { return t.px * up[0] + t.py * up[1] + t.pz * up[2]; };
    auto same = [](const FTr& a, const FTr& b) { return std::fabs(a.qx - b.qx) + std::fabs(a.qy - b.qy) + std::fabs(a.qz - b.qz) + std::fabs(a.qw - b.qw); };
    // heel up 30: the ankle rises, the shoe's tip (9.4 cm past the toe bone) stays; 2026-12-05: the toes take a quarter of
    // the lift (about the tip), the foot the whole lift
    BoardFeet f;
    f.lift[0] = 30.f;
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f));
    CHECK(h(cs[lf]) > h(base[lf]) + 2.f);
    float fwd[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
    const float fu = fwd[0] * up[0] + fwd[1] * up[1] + fwd[2] * up[2];
    for (int k = 0; k < 3; k++) fwd[k] -= fu * up[k];
    const float fl = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    float tipL[3] = {fwd[0] / fl * 9.4f, fwd[1] / fl * 9.4f, fwd[2] / fl * 9.4f};   // the tip, in the toe's frame
    QRotVec(QInv(TrQ(base[lt])), tipL[0], tipL[1], tipL[2]);
    float tip0[3] = {tipL[0], tipL[1], tipL[2]}, tip1[3] = {tipL[0], tipL[1], tipL[2]};
    QRotVec(TrQ(base[lt]), tip0[0], tip0[1], tip0[2]);
    QRotVec(TrQ(cs[lt]), tip1[0], tip1[1], tip1[2]);
    CHECK_NEAR(base[lt].px + tip0[0], cs[lt].px + tip1[0], 0.02);
    CHECK_NEAR(base[lt].py + tip0[1], cs[lt].py + tip1[1], 0.02);
    CHECK_NEAR(base[lt].pz + tip0[2], cs[lt].pz + tip1[2], 0.02);
    const Quat dt = QMul(TrQ(cs[lt]), QInv(TrQ(base[lt])));
    CHECK_NEAR(2.0 * std::acos(std::fmin(1.0, std::fabs((double)dt.w))) * 57.29578, 7.5, 0.1);   // the toes tilt a quarter
    {   // a small lift: the toes take it all up to the toe cap's curve (7 deg), so the shoe rolls onto its front at once
        auto toeTurn = [&](float lift) {
            BoardFeet g; g.lift[0] = lift;
            std::vector<FTr> p = base;
            ApplyBoardFeet(p.data(), n, rig, g);
            const Quat q = QMul(TrQ(p[lt]), QInv(TrQ(base[lt])));
            return 2.0 * std::acos(std::fmin(1.0, std::fabs((double)q.w))) * 57.29578;
        };
        CHECK_NEAR(toeTurn(5.f), 5.0, 0.1);
        CHECK_NEAR(toeTurn(13.f), 7.0, 0.1);
        CHECK_NEAR(toeTurn(41.f), 10.25, 0.1);
    }
    {   // the foot turned the whole lift
        const Quat df = QMul(TrQ(cs[lf]), QInv(TrQ(base[lf])));
        CHECK_NEAR(2.0 * std::acos(std::fmin(1.0, std::fabs((double)df.w))) * 57.29578, 30.0, 0.1);
    }
    CHECK_NEAR(D(cs[lf], cs[lt]), D(base[lf], base[lt]), 0.01);   // the foot keeps its length
    CHECK_NEAR(D(cs[rig.thigh[0]], cs[lk]), D(base[rig.thigh[0]], base[lk]), 0.01);
    CHECK_NEAR(D(cs[lk], cs[lf]), D(base[lk], base[lf]), 0.01);
    // toes up 20: the toes rise and turn with the foot
    BoardFeet g;
    g.lift[0] = -20.f;
    std::vector<FTr> tp = base;
    CHECK(ApplyBoardFeet(tp.data(), n, rig, g));
    CHECK(h(tp[lt]) > h(base[lt]) + 1.f);
    CHECK(same(tp[lt], base[lt]) > 1e-3f);
    CHECK_NEAR(D(tp[lf], tp[lt]), D(base[lf], base[lt]), 0.01);
    CHECK_NEAR(D(tp[rig.foot[1]], base[rig.foot[1]]), 0.0, 1e-4);   // the other foot is untouched
    // a mirrored clip: the same lift on the other foot
    const BoardFeet m = MirrorBoardFeet(base.data(), rig, f);
    CHECK(m.lift[1] == 30.f && m.lift[0] == 0.f);
}

// 2026-12-05 (owner): a foot slid toward the nose follows the kick (raised, sole tilted); one rotation handle gives
// both the turn and the heel / tip lift
TEST(board_feet_follow_the_kick_and_rotation_handle) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0];
    // a deck under the left foot: its up = the sole's up, the ankle 20 cm toward the nose and 12 cm above it
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    float n0[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
    if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
    const float z[3] = {0.f, 0.f, 1.f};
    const float c[3] = {z[1] * n0[2] - z[2] * n0[1], z[2] * n0[0] - z[0] * n0[2], z[0] * n0[1] - z[1] * n0[0]};
    BoardPose deck;
    deck.q = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});   // (0, 0, 1) turned onto n0
    float dx[3] = {1.f, 0.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
    QRotVec(deck.q, dx[0], dx[1], dx[2]);
    QRotVec(deck.q, up[0], up[1], up[2]);
    for (int k = 0; k < 3; k++) deck.p[k] = (&base[lf].px)[k] - dx[k] * 20.f - up[k] * 12.f;
    auto along = [&](const FTr& t, const float a[3]) { return (t.px - deck.p[0]) * a[0] + (t.py - deck.p[1]) * a[1] + (t.pz - deck.p[2]) * a[2]; };
    const float target[3] = {base[lf].px + dx[0] * 10.f, base[lf].py + dx[1] * 10.f, base[lf].pz + dx[2] * 10.f};
    float sl[2];
    FootSlideToward(base.data(), rig, 0, target, sl, &deck);
    BoardFeet f; f.slide[0][0] = sl[0]; f.slide[0][1] = sl[1];
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
    // the heel, the ball and the tip are snapped onto the deck's surface, the kick included (in contact with it)
    const int lt = rig.toe[0];
    float tipLocal[3] = {0.f, 0.f, 0.f};
    float heelLocal[3] = {0.f, 0.f, 0.f};   // set on the first call (the game's pose)
    auto shoe = [&](const std::vector<FTr>& p, float out[3][2]) {   // [heel, ball, tip] x [along the deck, gap over the kick]
        const float A[3] = {p[lf].px, p[lf].py, p[lf].pz}, B[3] = {p[lt].px, p[lt].py, p[lt].pz};
        const float h = (A[0] - B[0]) * up[0] + (A[1] - B[1]) * up[1] + (A[2] - B[2]) * up[2];
        float H[3], fw[3];   // the heel: carried by the foot bone, placed on the game's pose
        if (heelLocal[0] == 0.f && heelLocal[1] == 0.f && heelLocal[2] == 0.f) {
            for (int k = 0; k < 3; k++) heelLocal[k] = -up[k] * h;
            QRotVec(QInv(TrQ(p[lf])), heelLocal[0], heelLocal[1], heelLocal[2]);
        }
        float hl[3] = {heelLocal[0], heelLocal[1], heelLocal[2]};
        QRotVec(TrQ(p[lf]), hl[0], hl[1], hl[2]);
        for (int k = 0; k < 3; k++) { H[k] = A[k] + hl[k]; fw[k] = B[k] - H[k]; }
        const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        float T[3];   // the tip: carried by the toe bone (it bends), placed on the game's pose
        if (tipLocal[0] == 0.f && tipLocal[1] == 0.f && tipLocal[2] == 0.f) {
            for (int k = 0; k < 3; k++) tipLocal[k] = fw[k] / l * 9.4f;
            QRotVec(QInv(TrQ(p[lt])), tipLocal[0], tipLocal[1], tipLocal[2]);
        }
        float tl[3] = {tipLocal[0], tipLocal[1], tipLocal[2]};
        QRotVec(TrQ(p[lt]), tl[0], tl[1], tl[2]);
        for (int k = 0; k < 3; k++) T[k] = B[k] + tl[k];
        const float* pts[3] = {H, B, T};
        for (int i = 0; i < 3; i++) {
            float xa = 0.f, ha = 0.f;
            for (int k = 0; k < 3; k++) { xa += (pts[i][k] - deck.p[k]) * dx[k]; ha += (pts[i][k] - deck.p[k]) * up[k]; }
            out[i][0] = xa; out[i][1] = ha - DeckKick(xa);
        }
    };
    float s0[3][2], s1[3][2];
    shoe(base, s0); shoe(cs, s1);
    CHECK(s1[0][0] > s0[0][0] + 5.f);   // it did move toward the nose
    // 2026-12-05 (owner: a contact, no offset): heel, ball and tip on the deck's surface (kDeckTopOverFlipper over the
    // Flipper), the tip point kTipSoleRise lower (the toe cap curves up)
    const float want = kDeckTopOverFlipper + kSoleOverDeck;   // 2026-12-07: the soles 0.2 cm over the surface
    std::printf("feet snap: game ball %.2f cm over the deck top, snapped onto it\n", s0[1][1] - kDeckTopOverFlipper);
    CHECK_NEAR(s1[0][1], want, 0.15);
    CHECK_NEAR(s1[1][1], want, 0.15);
    CHECK_NEAR(s1[2][1], want - kTipSoleRise, 0.15);
    {   // the game's foot 2 cm over the deck's top: brought down onto it as soon as the foot moves (no gap kept)
        std::vector<FTr> up8 = base;
        const float lift8 = 2.f + kDeckTopOverFlipper - s0[1][1];
        for (int i = 0; i < n; i++) if (rig.footSide[i] == 0) { up8[i].px += up[0] * lift8; up8[i].py += up[1] * lift8; up8[i].pz += up[2] * lift8; }
        float u0[3][2], u1[3][2];
        shoe(up8, u0);
        std::vector<FTr> c8 = up8;
        CHECK(ApplyBoardFeet(c8.data(), n, rig, f, &deck));
        shoe(c8, u1);
        CHECK_NEAR(u0[1][1], kDeckTopOverFlipper + 2.f, 0.05);
        CHECK_NEAR(u1[0][1], want, 0.15);
        CHECK_NEAR(u1[1][1], want, 0.15);
        CHECK_NEAR(u1[2][1], want - kTipSoleRise, 0.15);
    }
    // the same after a turn of 50 degrees with that slide: the toes swing over another part of the deck
    BoardFeet tf = f; tf.turn[0] = 50.f;
    std::vector<FTr> ct = base;
    CHECK(ApplyBoardFeet(ct.data(), n, rig, tf, &deck));
    shoe(ct, s1);
    CHECK_NEAR(s1[0][1], want, 0.15);
    CHECK_NEAR(s1[1][1], want, 0.15);
    CHECK_NEAR(s1[2][1], want - kTipSoleRise, 0.15);
    CHECK_NEAR(D(cs[rig.thigh[0]], cs[lk]), D(base[rig.thigh[0]], base[lk]), 0.01);
    // rotation handle: turn 20 + heel 25, found back from the foot's rotation
    BoardFeet g; g.turn[0] = 20.f; g.lift[0] = 25.f;
    std::vector<FTr> tl = base;
    ApplyBoardFeet(tl.data(), n, rig, g);
    float turn, lift;
    FootTurnLiftOf(base.data(), rig, 0, TrQ(tl[lf]), nullptr, turn, lift);
    CHECK_NEAR(turn, 20.0, 0.2);
    CHECK_NEAR(lift, 25.0, 0.2);
    g.lift[0] = -15.f;
    tl = base;
    ApplyBoardFeet(tl.data(), n, rig, g);
    FootTurnLiftOf(base.data(), rig, 0, TrQ(tl[lf]), nullptr, turn, lift);
    CHECK_NEAR(lift, -15.0, 0.2);
}

// 2026-12-05 (owner: the rings spun out of control): the foot handles of a grind clip in the editor. The vertical
// arrow sets the heel lift whose ankle reaches the arrow, or the toes going down; the ring adds its steps to the turn.
TEST(board_feet_editor_lift_and_turn_handles) {
    EditorDoc d;
    std::string err;
    CHECK(d.LoadSkeleton(SkelJson2(), err));
    CHECK(d.LoadFigure(FigJson2(), err));
    FigureVariant g; g.state = ST_Grind; g.trick = "BS_Smith";
    d.NewClip(g);
    CHECK(d.BoardFeetOn());
    std::vector<FTr> cs;
    d.ComponentPose(0.f, cs, false);
    const int lf = RIdx("AMXX_L_Foot");
    const PelvisRig rig = BuildPelvisRig(RefNames(), RefParents().data(), (int)RefParents().size());
    float up[3];
    FootLiftUp(cs.data(), rig, 0, nullptr, up);
    const float target[3] = {cs[lf].px + up[0] * 3.f, cs[lf].py + up[1] * 3.f, cs[lf].pz + up[2] * 3.f};
    CHECK(d.BoardFootLiftTo(0, target, 0.f));
    CHECK(d.clip().boardFeet.lift[0] > 0.f);
    std::vector<FTr> after;
    d.ComponentPose(0.f, after, false);
    const float rise = (after[lf].px - cs[lf].px) * up[0] + (after[lf].py - cs[lf].py) * up[1] + (after[lf].pz - cs[lf].pz) * up[2];
    CHECK_NEAR(rise, 3.0, 0.4);   // whole degrees: about 3 cm
    const float down[3] = {cs[lf].px - up[0] * 4.f, cs[lf].py - up[1] * 4.f, cs[lf].pz - up[2] * 4.f};
    CHECK(d.BoardFootLiftTo(0, down, 0.f));
    CHECK(d.clip().boardFeet.lift[0] == -12.f);   // 3 degrees per cm, toes up
    d.BoardFootTurnBy(0, 10.f);
    d.BoardFootTurnBy(0, 5.f);
    CHECK(d.clip().boardFeet.turn[0] == 15.f);
    d.BoardFootTurnBy(0, 500.f);
    CHECK(d.clip().boardFeet.turn[0] == kFootTurnMax);
}

// 2026-12-05: the editor's slide handle on a recorded deck tilted 12 deg against the game's sole. The snap lays the sole
// on the deck (a roll about the middle of the sole), which moves the ankle ~2 cm off the plain slide; BoardFootTo
// corrects the slide on the ankle as it lands, so the foot ends at the gizmo (and does not creep frame after frame).
TEST(board_feet_editor_slide_handle_lands_on_a_tilted_deck) {
    const int n = (int)RefNames().size();
    FigureRec r; r.figure = "NoseManual"; r.bones = n;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < n; b++) r.frames.push_back(b == RIdx("AMXX_L_Calf") || b == RIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
    }
    FigureVariant g; g.state = ST_Grind; g.trick = "BS_Smith";
    std::string err;
    std::vector<FTr> cs;
    {   // the game's pose, without a deck
        EditorDoc d0;
        CHECK(d0.LoadSkeleton(SkelJson2(), err) && d0.LoadFigure(FigureToJson(r), err));
        d0.NewClip(g);
        d0.ComponentPose(0.f, cs, false);
    }
    const PelvisRig rig = BuildPelvisRig(RefNames(), RefParents().data(), n);
    const int lf = rig.foot[0], lk = rig.calf[0];
    CHECK((int)cs.size() == n);
    if ((int)cs.size() != n) return;
    BoardPose deck;   // as board_feet_stay_on_the_deck: up = the sole's up tilted 12 deg, turned 30; the game's ball 0.2 cm
    {                 // over the deck's top (in the leg's reach: the snap keeps that height)
        const int lt = rig.toe[0];
        const float kv[3] = {cs[lk].px - cs[lf].px, cs[lk].py - cs[lf].py, cs[lk].pz - cs[lf].pz};
        float n0[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(cs[lf]), n0[0], n0[1], n0[2]);
        if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
        const float c[3] = {-n0[1], n0[0], 0.f};
        const Quat qUp = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});
        auto aa = [](const float a[3], float deg) { const float h = deg * 0.5f / 57.29578f; return Quat{a[0] * std::sin(h), a[1] * std::sin(h), a[2] * std::sin(h), std::cos(h)}; };
        float ta[3] = {0.6f, 0.8f, 0.f};
        QRotVec(qUp, ta[0], ta[1], ta[2]);
        deck.q = QNorm(QMul(aa(ta, 12.f), QMul(aa(n0, 30.f), qUp)));
        float u[3] = {0.f, 0.f, 1.f};
        QRotVec(deck.q, u[0], u[1], u[2]);
        for (int k = 0; k < 3; k++) deck.p[k] = (&cs[lt].px)[k] - u[k] * 2.5f;
    }
    for (int i = 0; i < 31; i++) r.board.push_back(deck);
    EditorDoc d;
    CHECK(d.LoadSkeleton(SkelJson2(), err) && d.LoadFigure(FigureToJson(r), err));
    d.NewClip(g);
    BoardPose got;
    CHECK(d.BoardFeetOn() && d.BoardAt(0.f, got));
    float dx[3] = {1.f, 0.f, 0.f}, dy[3] = {0.f, 1.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
    QRotVec(got.q, dx[0], dx[1], dx[2]); QRotVec(got.q, dy[0], dy[1], dy[2]); QRotVec(got.q, up[0], up[1], up[2]);
    float worst = 0.f;
    for (const float m : {4.f, -3.f}) {   // two drags, the second from where the first left the foot
        std::vector<FTr> now;
        d.ComponentPose(0.f, now, false);
        const float target[3] = {now[lf].px + dx[0] * m + dy[0] * 2.f, now[lf].py + dx[1] * m + dy[1] * 2.f, now[lf].pz + dx[2] * m + dy[2] * 2.f};
        CHECK(d.BoardFootTo(0, target, 0.f));
        std::vector<FTr> after;
        d.ComponentPose(0.f, after, false);
        float e[3] = {target[0] - after[lf].px, target[1] - after[lf].py, target[2] - after[lf].pz};
        const float eu = e[0] * up[0] + e[1] * up[1] + e[2] * up[2];
        for (int k = 0; k < 3; k++) e[k] -= eu * up[k];
        worst = std::fmax(worst, std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]));
        const float full = D(cs[rig.thigh[0]], cs[lk]) + D(cs[lk], cs[lf]);
        CHECK(D(after[rig.thigh[0]], after[lf]) / full < 0.995f);   // in the leg's reach (else the leg, not the slide, decides)
    }
    std::printf("slide handle on a tilted deck: the ankle lands %.2f cm from the gizmo at worst\n", worst);
    CHECK(worst < 0.15f);   // the slide is stored in tenths of a cm
}

// 2026-12-05 (owner: on BS Smith the lifted heel's tip could be pulled off the board): heel up, the tip stays inside
// the deck's outline whatever the slide
TEST(board_feet_lifted_heel_keeps_the_tip_on_the_deck) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0], lt = rig.toe[0];
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    float n0[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
    if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
    const float c[3] = {-n0[1], n0[0], 0.f};
    BoardPose deck;   // up = the sole's up, centred under the foot
    deck.q = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});
    float dx[3] = {1.f, 0.f, 0.f}, dy[3] = {0.f, 1.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
    QRotVec(deck.q, dx[0], dx[1], dx[2]); QRotVec(deck.q, dy[0], dy[1], dy[2]); QRotVec(deck.q, up[0], up[1], up[2]);
    {   // centred under the game's tip, so the game's own tip is on the deck
        float fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
        const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        for (int k = 0; k < 3; k++) deck.p[k] = (&base[lt].px)[k] + fw[k] / l * 9.4f - up[k] * 2.f;
    }
    // 2026-12-05: the tip measured is the anchor (a point of the toe bone, taken flat on the game's pose: a slide or a
    // turn about the deck's up does not change it in the toe's frame), the very point the lift pivots on
    float anc[3];
    {
        float fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
        const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        for (int k = 0; k < 3; k++) anc[k] = fw[k] / l * 9.4f;
        QRotVec(QInv(TrQ(base[lt])), anc[0], anc[1], anc[2]);
    }
    for (float s0 : {-30.f, 30.f}) for (float s1 : {-30.f, 30.f}) {
        BoardFeet f; f.lift[0] = 30.f; f.slide[0][0] = s0; f.slide[0][1] = s1;
        std::vector<FTr> cs = base;
        CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
        float a[3] = {anc[0], anc[1], anc[2]};
        QRotVec(TrQ(cs[lt]), a[0], a[1], a[2]);
        float x = 0.f, y = 0.f;
        for (int k = 0; k < 3; k++) { const float t = (&cs[lt].px)[k] + a[k] - deck.p[k]; x += t * dx[k]; y += t * dy[k]; }
        CHECK(std::fabs(x) <= 39.75f + 0.05f && std::fabs(y) <= 10.25f + 0.05f);
    }
    // 2026-12-05 (owner: too little room across, then the heel not far enough): heel down, the middle of the sole
    // (7 cm behind the ball) is what stays on the deck: it reaches both edges, the toes or the heel may hang over
    float most = 0.f, least = 0.f;
    auto mid = [&](const std::vector<FTr>& p) {
        float fw[3] = {p[lt].px - p[lf].px, p[lt].py - p[lf].py, p[lt].pz - p[lf].pz};
        const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        float y = 0.f;
        for (int k = 0; k < 3; k++) y += ((&p[lt].px)[k] - fw[k] / l * 7.f - deck.p[k]) * dy[k];
        return y;
    };
    const float y0 = mid(base);   // the game's may already be past the edge: never further than it
    for (float s0 : {-30.f, 30.f}) for (float s1 : {-30.f, 30.f}) {
        BoardFeet f; f.slide[0][0] = s0; f.slide[0][1] = s1;
        std::vector<FTr> cs = base;
        ApplyBoardFeet(cs.data(), n, rig, f, &deck);
        const float y = mid(cs);
        most = std::fmax(most, y); least = std::fmin(least, y);
        CHECK(std::fabs(y) <= std::fmax(10.25f, std::fabs(y0)) + 1.0f);   // the snap's pitch moves the middle a little
    }
    CHECK(most - least > 15.f);   // most of the deck's 20.5 cm (the leg's reach shortens the far slides)
}

// 2026-12-05 (owner: while the heel rises, the sole's contact point must stay exactly where it is on the deck): one
// anchor (the shoe's tip) is snapped, kept inside the outline and pivoted on. Lifts of 1 to 60 degrees leave it at the
// same spot (along, across, over the surface) on the flat middle, on the nose and tail kicks (the deck model's), with the
// foot along the deck or across it, and pushed against the edge by the outline; the snap puts it at its height.
TEST(board_feet_heel_lift_keeps_the_anchor) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0], lt = rig.toe[0];
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    float n0[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
    if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
    const float c[3] = {-n0[1], n0[0], 0.f};
    const Quat qUp = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});   // the deck's up = the sole's up
    float fw0[3], tip0[3];   // the game's foot forward (flat) and its tip
    {
        float u[3] = {0.f, 0.f, 1.f};
        QRotVec(qUp, u[0], u[1], u[2]);
        for (int k = 0; k < 3; k++) fw0[k] = (&base[lt].px)[k] - (&base[lf].px)[k];
        const float fu = fw0[0] * u[0] + fw0[1] * u[1] + fw0[2] * u[2];
        for (int k = 0; k < 3; k++) fw0[k] -= fu * u[k];
        const float l = std::sqrt(fw0[0] * fw0[0] + fw0[1] * fw0[1] + fw0[2] * fw0[2]);
        for (int k = 0; k < 3; k++) { fw0[k] /= l; tip0[k] = (&base[lt].px)[k] + fw0[k] * 9.4f; }
    }
    int cases = 0, onKick = 0, clamped = 0, verified = 0, outOfReach = 0, pastEnd = 0;
    // yaw: the deck's X along the foot (0) or across it (90); the game's tip set at (ax, ay) on the deck
    for (float yaw : {0.f, 90.f}) for (float ax : {0.f, 34.f, -34.f}) for (float ay : {0.f, 9.f, -9.f}) for (float turn : {0.f, 60.f}) {
        BoardPose deck;
        {
            float u[3] = {0.f, 0.f, 1.f};
            QRotVec(qUp, u[0], u[1], u[2]);
            // the deck's X along the foot's forward, turned by yaw about its up
            float x0[3] = {1.f, 0.f, 0.f};
            QRotVec(qUp, x0[0], x0[1], x0[2]);
            // the turn that brings the deck's X onto fw0, about up
            const float cr[3] = {x0[1] * fw0[2] - x0[2] * fw0[1], x0[2] * fw0[0] - x0[0] * fw0[2], x0[0] * fw0[1] - x0[1] * fw0[0]};
            const float sn = cr[0] * u[0] + cr[1] * u[1] + cr[2] * u[2], cs0 = x0[0] * fw0[0] + x0[1] * fw0[1] + x0[2] * fw0[2];
            const float deg = std::atan2(sn, cs0) * 57.29578f + yaw;
            const float h = deg * 0.5f / 57.29578f;
            deck.q = QNorm(QMul(Quat{u[0] * std::sin(h), u[1] * std::sin(h), u[2] * std::sin(h), std::cos(h)}, qUp));
            float dx[3] = {1.f, 0.f, 0.f}, dy[3] = {0.f, 1.f, 0.f};
            QRotVec(deck.q, dx[0], dx[1], dx[2]); QRotVec(deck.q, dy[0], dy[1], dy[2]);
            const float top = kDeckTopOverFlipper + DeckKick(ax);   // the game's tip on the surface there
            for (int k = 0; k < 3; k++) deck.p[k] = tip0[k] - dx[k] * ax - dy[k] * ay - u[k] * top;
        }
        float dx[3] = {1.f, 0.f, 0.f}, dy[3] = {0.f, 1.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
        QRotVec(deck.q, dx[0], dx[1], dx[2]); QRotVec(deck.q, dy[0], dy[1], dy[2]); QRotVec(deck.q, up[0], up[1], up[2]);
        float anc[3];   // the same shoe-local tip anchor used by placement and heel lift
        CHECK(TestShoeTipAnchor(base, rig, 0, anc));
        auto at = [&](const std::vector<FTr>& p, float out[3]) {   // x, y on the deck, gap over the surface model
            float a[3] = {anc[0], anc[1], anc[2]};
            QRotVec(TrQ(p[lt]), a[0], a[1], a[2]);
            float d[3];
            for (int k = 0; k < 3; k++) d[k] = (&p[lt].px)[k] + a[k] - deck.p[k];
            out[0] = d[0] * dx[0] + d[1] * dx[1] + d[2] * dx[2];
            out[1] = d[0] * dy[0] + d[1] * dy[1] + d[2] * dy[2];
            out[2] = d[0] * up[0] + d[1] * up[1] + d[2] * up[2] - kDeckTopOverFlipper - DeckKick(out[0]);
        };
        const float gball = kSoleOverDeck;   // 2026-12-05: the ball in contact with the surface (2026-12-07: kSoleOverDeck over it); the anchor kTipSoleRise under it
        float ref[3] = {0.f, 0.f, 0.f}, refLift = 0.f;
        bool first = true, ok = true;
        for (float lift : {1.f, 10.f, 30.f, 60.f}) {
            BoardFeet f; f.lift[0] = lift; f.turn[0] = turn;
            std::vector<FTr> cs = base;
            CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
            float p[3];
            at(cs, p);
            // a leg that cannot reach (stretched straight) pulls the foot: a known limit (the tip turned onto the very end of
            // the nose here). The anchor is then only checked not to sink into the deck.
            auto D3 = [](const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); };
            const float full = D3(base[rig.thigh[0]], base[lk]) + D3(base[lk], base[lf]);
            if (D3(cs[rig.thigh[0]], cs[lf]) / full > 0.995f) {
                outOfReach++;
                CHECK(p[2] >= gball - kTipSoleRise - TipHeelUpDrop(lift) - 0.15f);
                continue;
            }
            verified++;
            if (first) {
                for (int k = 0; k < 3; k++) ref[k] = p[k];
                refLift = lift;
                first = false;
                CHECK_NEAR(p[2], gball - kTipSoleRise - TipHeelUpDrop(lift), 0.15);   // snapped at its height (on a kick too; lower with the heel up)
                // 2026-12-05: past the deck's end: a known limit, not clamped harder (owner: no strict clamp). With the
                // foot turned 60 deg at the nose's corner the outline's 3 passes and the re-snap on the 23 deg kick do not
                // settle; counted and printed
                if (std::fabs(p[0]) > 39.75f + 0.05f) {
                    pastEnd++;
                    std::printf("anchor: past the deck's end, yaw %.0f at (%.0f, %.0f) turn %.0f lift %.0f: x %.2f y %.2f\n", yaw, ax, ay, turn, lift, p[0], p[1]);
                }
                if (std::fabs(p[0]) > kTailStart + 0.5f) onKick++;   // past the nearer kick start (board.h)
                if (std::fabs(std::fabs(p[1]) - 10.25f) < 0.05f) clamped++;
                continue;
            }
            const float dz = p[2] + TipHeelUpDrop(lift) - (ref[2] + TipHeelUpDrop(refLift));   // heel up the tip sits lower (pelvis.h)
            const bool same = std::fabs(p[0] - ref[0]) < 0.05f && std::fabs(p[1] - ref[1]) < 0.05f && std::fabs(dz) < 0.05f;
            if (!same) {
                ok = false;
                std::printf("anchor moved: yaw %.0f at (%.0f, %.0f) turn %.0f lift %.0f: %+.2f %+.2f %+.2f\n", yaw, ax, ay, turn, lift,
                            p[0] - ref[0], p[1] - ref[1], dz);
            }
        }
        CHECK(ok);
        cases++;
    }
    std::printf("anchor: %d cases, %d placements checked, %d out of the leg's reach, %d on a kick, %d against the edge\n", cases,
                verified, outOfReach, onKick, clamped);
    CHECK(outOfReach <= 8 && verified >= 136);   // 2026-12-05: the foot turns about the ball, the ankle rises more
    CHECK(pastEnd == 0);   // (2026-12-05: 1 to 2 corner cases before each outline pass measured from its own pose)   // all but a few straight-leg ones (36 cases x 4 lifts = 144)
    {   // "Feet snap the board" off (no deck): the lift pivots on the same anchor, taken flat on the foot's own sole
        float u[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(base[lf]), u[0], u[1], u[2]);
        if (u[0] * kv[0] + u[1] * kv[1] + u[2] * kv[2] < 0.f) for (float& x : u) x = -x;
        float anc[3], fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
        const float fu = fw[0] * u[0] + fw[1] * u[1] + fw[2] * u[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * u[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        for (int k = 0; k < 3; k++) anc[k] = fw[k] / l * 9.4f;
        QRotVec(QInv(TrQ(base[lt])), anc[0], anc[1], anc[2]);
        auto tip = [&](const std::vector<FTr>& p, float out[3]) {
            float a[3] = {anc[0], anc[1], anc[2]};
            QRotVec(TrQ(p[lt]), a[0], a[1], a[2]);
            for (int k = 0; k < 3; k++) out[k] = (&p[lt].px)[k] + a[k];
        };
        float t0[3];
        tip(base, t0);
        for (float lift : {10.f, 30.f}) {
            BoardFeet f; f.lift[0] = lift;
            std::vector<FTr> cs = base;
            CHECK(ApplyBoardFeet(cs.data(), n, rig, f, nullptr));
            float t1[3];
            tip(cs, t1);
            CHECK_NEAR(t1[0], t0[0], 0.05); CHECK_NEAR(t1[1], t0[1], 0.05); CHECK_NEAR(t1[2], t0[2], 0.05);
        }
    }
    CHECK(onKick >= 8);    // the kick cases did put the anchor on the nose or tail kick
    CHECK(clamped >= 1);   // and the outline was at work in some
}

// 2026-12-05 (owner): "Feet snap the board" off: in game the feet do not use the deck at all
TEST(board_feet_snap_off_ignores_the_deck) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(RefPositions());
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.05f; c.mirror = false;
    c.boardFeet.slide[0][0] = 25.f; c.boardFeet.slide[0][1] = 25.f; c.boardFeet.snap = false;
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.grind = true;
    gs.boardOk = true;   // a deck right under the foot, tiny: snapping would hold the foot on it
    gs.board.q = QIdent;
    const std::vector<FTr> base = BentPose();
    for (int k = 0; k < 3; k++) gs.board.p[k] = (&base[rig.foot[0]].px)[k];
    // 2026-12-08: grinds seat each foot by the game's own gap (automatic seating): the deck 40 cm under the game's foot,
    // so this foot is free and moved from the game's foot as without a deck
    gs.board.p[2] -= 40.f;
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); pl->PostApply(cs.data(), n); }
    std::vector<FTr> free = base;
    BoardFeet f = c.boardFeet;
    ApplyBoardFeet(free.data(), n, rig, f, nullptr);
    CHECK_NEAR(D(cs[rig.foot[0]], free[rig.foot[0]]), 0.0, 0.05);
}

// 2026-12-05 (owner: in the Studio the back foot did not follow the tail): the game's back foot lies ACROSS the deck on
// the tail's slope (its sole on the surface there, x -31); slid toward the middle onto the flat part it loses that lean
// (the clip's own orientation is kept, turned only by the change of slope) and stays on the deck.
TEST(board_feet_back_foot_slid_off_the_tail_lies_flat) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0], lt = rig.toe[0];
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    float n0[3] = {1.f, 0.f, 0.f};   // the sole's up
    QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
    if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
    float fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
    const float fu = fw[0] * n0[0] + fw[1] * n0[1] + fw[2] * n0[2];
    for (int k = 0; k < 3; k++) fw[k] -= fu * n0[k];
    const float fl = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    for (float& x : fw) x /= fl;
    // the deck's frame: Y = the foot's forward (across), up = the sole's up; then turned about Y so that the surface's
    // normal at x -31 (on the tail) is the sole's up
    float lat[3] = {fw[1] * n0[2] - fw[2] * n0[1], fw[2] * n0[0] - fw[0] * n0[2], fw[0] * n0[1] - fw[1] * n0[0]};   // X = Y x up
    const float tilt = std::atan(DeckKickSlope(-31.f));   // < 0: the tail rises toward -X, its normal leans toward +X
    float dx[3], up[3];
    for (int k = 0; k < 3; k++) { dx[k] = lat[k] * std::cos(tilt) - n0[k] * std::sin(tilt); up[k] = n0[k] * std::cos(tilt) + lat[k] * std::sin(tilt); }
    // frame (dx, fw, up) -> quaternion
    BoardPose deck;
    {
        const float m[3][3] = {{dx[0], fw[0], up[0]}, {dx[1], fw[1], up[1]}, {dx[2], fw[2], up[2]}};
        const float tr = m[0][0] + m[1][1] + m[2][2];
        Quat q;
        if (tr > 0.f) { const float s = std::sqrt(tr + 1.f) * 2.f; q = Quat{(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, 0.25f * s}; }
        else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s = std::sqrt(1.f + m[0][0] - m[1][1] - m[2][2]) * 2.f; q = Quat{0.25f * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s}; }
        else if (m[1][1] > m[2][2]) { const float s = std::sqrt(1.f + m[1][1] - m[0][0] - m[2][2]) * 2.f; q = Quat{(m[0][1] + m[1][0]) / s, 0.25f * s, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s}; }
        else { const float s = std::sqrt(1.f + m[2][2] - m[0][0] - m[1][1]) * 2.f; q = Quat{(m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25f * s, (m[1][0] - m[0][1]) / s}; }
        deck.q = QNorm(q);
    }
    // the middle of the sole at x -31, on the surface there
    for (int k = 0; k < 3; k++) deck.p[k] = (&base[lt].px)[k] - fw[k] * 7.f + dx[k] * 31.f - up[k] * (kDeckTopOverFlipper + DeckKick(-31.f));
    auto lean = [&](const std::vector<FTr>& p) {   // the sole normal along the deck's X, against its up (deg)
        float s[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(p[lf]), s[0], s[1], s[2]);
        if (s[0] * n0[0] + s[1] * n0[1] + s[2] * n0[2] < 0.f) for (float& x : s) x = -x;
        return std::atan2(-(s[0] * dx[0] + s[1] * dx[1] + s[2] * dx[2]), s[0] * up[0] + s[1] * up[1] + s[2] * up[2]) * 57.29578f;
    };
    const float target[3] = {base[lf].px + dx[0] * 13.f, base[lf].py + dx[1] * 13.f, base[lf].pz + dx[2] * 13.f};   // to -18: flat
    float sl[2];
    FootSlideToward(base.data(), rig, 0, target, sl, &deck);
    BoardFeet f; f.slide[0][0] = sl[0]; f.slide[0][1] = sl[1];
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
    const float xm = ((cs[lt].px - fw[0] * 7.f - deck.p[0]) * dx[0] + (cs[lt].py - fw[1] * 7.f - deck.p[1]) * dx[1] + (cs[lt].pz - fw[2] * 7.f - deck.p[2]) * dx[2]);
    const float gb = (cs[lt].px - deck.p[0]) * up[0] + (cs[lt].py - deck.p[1]) * up[1] + (cs[lt].pz - deck.p[2]) * up[2] - kDeckTopOverFlipper
                     - DeckKick((cs[lt].px - deck.p[0]) * dx[0] + (cs[lt].py - deck.p[1]) * dx[1] + (cs[lt].pz - deck.p[2]) * dx[2]);
    std::printf("back foot off the tail: lean %.1f deg at x -31 (surface %.1f), %.1f deg at x %.1f (surface %.1f), ball %.2f cm over it\n",
                lean(base), std::atan(DeckKickSlope(-31.f)) * 57.29578f, lean(cs), xm, std::atan(DeckKickSlope(xm)) * 57.29578f, gb);
    CHECK(lean(base) < -10.f);                   // on the tail, the sole leaned with it
    CHECK(xm > -22.f);                           // slid onto the flat part (the tail starts at 24)
    CHECK(std::fabs(lean(cs)) < 1.f);            // and now lies flat on it
    CHECK_NEAR(gb, kSoleOverDeck, 0.15);         // in contact (2026-12-07: kSoleOverDeck over the surface)
}

// 2026-12-05 (owner: the foot did not tilt with the nose / tail): a foot ACROSS the deck slid onto the kick rolls with it
TEST(board_feet_across_the_deck_tilt_on_the_kick) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0], lt = rig.toe[0];
    const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
    float n0[3] = {1.f, 0.f, 0.f};   // the sole's up
    QRotVec(TrQ(base[lf]), n0[0], n0[1], n0[2]);
    if (n0[0] * kv[0] + n0[1] * kv[1] + n0[2] * kv[2] < 0.f) for (float& x : n0) x = -x;
    float fw[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
    const float fu = fw[0] * n0[0] + fw[1] * n0[1] + fw[2] * n0[2];
    for (int k = 0; k < 3; k++) fw[k] -= fu * n0[k];
    const float fl = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    for (float& x : fw) x /= fl;
    // the deck: up = the sole's up, Y = the foot's forward (the foot lies across it), X = Y x Z
    const float c[3] = {-n0[1], n0[0], 0.f};
    const Quat q1 = QNorm(Quat{c[0], c[1], c[2], 1.f + n0[2]});
    float y1[3] = {0.f, 1.f, 0.f};
    QRotVec(q1, y1[0], y1[1], y1[2]);
    const float cr[3] = {y1[1] * fw[2] - y1[2] * fw[1], y1[2] * fw[0] - y1[0] * fw[2], y1[0] * fw[1] - y1[1] * fw[0]};
    const float ang = std::atan2(cr[0] * n0[0] + cr[1] * n0[1] + cr[2] * n0[2], y1[0] * fw[0] + y1[1] * fw[1] + y1[2] * fw[2]);
    const Quat qz = Quat{n0[0] * std::sin(ang * 0.5f), n0[1] * std::sin(ang * 0.5f), n0[2] * std::sin(ang * 0.5f), std::cos(ang * 0.5f)};
    BoardPose deck;
    deck.q = QNorm(QMul(qz, q1));
    float dx[3] = {1.f, 0.f, 0.f}, up[3] = {0.f, 0.f, 1.f};
    QRotVec(deck.q, dx[0], dx[1], dx[2]); QRotVec(deck.q, up[0], up[1], up[2]);
    // the middle of the sole 16 cm toward the nose, on the flat part (the nose kick starts at kNoseStart, 26 cm)
    for (int k = 0; k < 3; k++) deck.p[k] = (&base[lt].px)[k] - fw[k] * 7.f - dx[k] * 16.f - up[k] * 4.f;
    const float target[3] = {base[lf].px + dx[0] * 18.f, base[lf].py + dx[1] * 18.f, base[lf].pz + dx[2] * 18.f};   // to 34: on the kick
    float sl[2];
    FootSlideToward(base.data(), rig, 0, target, sl, &deck);
    BoardFeet f; f.slide[0][0] = sl[0]; f.slide[0][1] = sl[1];
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
    float n1[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(cs[lf]), n1[0], n1[1], n1[2]);
    if (n1[0] * n0[0] + n1[1] * n0[1] + n1[2] * n0[2] < 0.f) for (float& x : n1) x = -x;
    const float lean = n1[0] * dx[0] + n1[1] * dx[1] + n1[2] * dx[2];
    CHECK(lean < -0.2f);   // leans back like the rising nose (sin 20 deg = 0.34)
}

// 2026-12-05 (owner: in the Studio the shoe's tip did not follow the nose / tail enough). The game's foot is not parallel
// to the Flipper's up in grinds (foot X . board up measured 0.95 to 1.0), so the deck is set rolled / pitched against the
// game's sole here. On the deck model (2.3 cm over the Flipper + DeckKick(x), flat across: the Studio draws the same), the
// snapped shoe must: have its heel, ball and anchor (tip) at their height; keep the anchor fixed while the heel rises,
// the lift adding no sideways tilt; and sideways, with SoleTilt::FlatOnDeck (comparison): no tilt against the surface's
// local normal at the middle of its sole (normal = up - DeckKickSlope(x) dx, as board_mesh.cpp); with SoleTilt::Kept
// (the player and the editor, owner: keep the foot's orientation): the game's own tilt against that surface kept.
// Cases: lift 0 (a tiny turn starts the placement) then 10 to 60; x = 0, +-31 (the kick's bend), +-34, +-37 (straight
// kick); y = 0, +-7; foot along / across; deck tilted against the foot; one arbitrary world frame.
TEST(board_feet_follow_the_local_surface) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base0 = BentPose();
    const int lf = rig.foot[0], lk = rig.calf[0], lt = rig.toe[0];
    auto aa = [](const float a[3], float deg) {
        const float h = deg * 0.5f / 57.29578f, s = std::sin(h);
        return Quat{a[0] * s, a[1] * s, a[2] * s, std::cos(h)};
    };
    auto D3 = [](const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); };
    auto dot = [](const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    auto norm = [](float a[3]) { const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); if (l > 1e-6f) for (int k = 0; k < 3; k++) a[k] /= l; };
    auto cross = [](const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; };
    for (int mode = 0; mode < 2; mode++) {
    const SoleTilt tm = mode ? SoleTilt::Kept : SoleTilt::FlatOnDeck;
    float worstSide = 0.f, worstSideKick = 0.f, worstSideLifted = 0.f, worstSideBefore = 0.f, worstGap = 0.f, worstMove = 0.f;
    int overEdge = 0;   // the game's tip past the deck's outline before the lift: the lift brings it in once (KeepShoePointOnDeck)
    int lift0OutOfReach[3] = {0, 0, 0};   // per tilt (0, 15, -30): the placements before the lift the leg cannot reach
    int checked = 0, outOfReach = 0;
    for (int world = 0; world < 2; world++) {
        // world 1: the whole scene (pose and deck) turned to an arbitrary frame
        std::vector<FTr> base = base0;
        Quat wq = QIdent;
        if (world) {
            const float wa[3] = {0.3f, -0.8f, 0.52f};
            float w[3] = {wa[0], wa[1], wa[2]};
            norm(w);
            wq = aa(w, 73.f);
            for (FTr& t : base) {
                QRotVec(wq, t.px, t.py, t.pz);
                const Quat q = QNorm(QMul(wq, TrQ(t)));
                t.qx = q.x; t.qy = q.y; t.qz = q.z; t.qw = q.w;
            }
        }
        float nS[3] = {1.f, 0.f, 0.f};   // the game's sole normal (foot X, toward the knee)
        QRotVec(TrQ(base[lf]), nS[0], nS[1], nS[2]);
        {
            const float kv[3] = {base[lk].px - base[lf].px, base[lk].py - base[lf].py, base[lk].pz - base[lf].pz};
            if (dot(nS, kv) < 0.f) for (float& x : nS) x = -x;
        }
        float fw0[3] = {base[lt].px - base[lf].px, base[lt].py - base[lf].py, base[lt].pz - base[lf].pz};
        { const float d = dot(fw0, nS); for (int k = 0; k < 3; k++) fw0[k] -= d * nS[k]; norm(fw0); }
        float lat0[3];
        cross(nS, fw0, lat0);
        const float tip0[3] = {base[lt].px + fw0[0] * 9.4f, base[lt].py + fw0[1] * 9.4f, base[lt].pz + fw0[2] * 9.4f};
        for (float yaw : {0.f, 90.f}) for (float tilt : {0.f, 15.f, -30.f}) for (float ax : {0.f, 31.f, -31.f, 34.f, -34.f, 37.f, -37.f}) for (float ay : {0.f, 7.f, -7.f}) {
            // the deck: X along the foot (yaw 0) or across it (90), then tilted against the game's sole (a roll about
            // the foot's forward and half as much pitch about its side); the game's tip set over (ax, ay)
            float dxv[3], dyv[3], upv[3];
            BoardPose deck;
            {
                Quat q = QIdent;   // frame (fw0, lat0, nS) as the deck's (X, Y, up)
                const float m[3][3] = {{fw0[0], lat0[0], nS[0]}, {fw0[1], lat0[1], nS[1]}, {fw0[2], lat0[2], nS[2]}};
                const float tr = m[0][0] + m[1][1] + m[2][2];
                if (tr > 0.f) { const float s = std::sqrt(tr + 1.f) * 2.f; q = Quat{(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, 0.25f * s}; }
                else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s = std::sqrt(1.f + m[0][0] - m[1][1] - m[2][2]) * 2.f; q = Quat{0.25f * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s}; }
                else if (m[1][1] > m[2][2]) { const float s = std::sqrt(1.f + m[1][1] - m[0][0] - m[2][2]) * 2.f; q = Quat{(m[0][1] + m[1][0]) / s, 0.25f * s, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s}; }
                else { const float s = std::sqrt(1.f + m[2][2] - m[0][0] - m[1][1]) * 2.f; q = Quat{(m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25f * s, (m[1][0] - m[0][1]) / s}; }
                q = QNorm(q);
                q = QNorm(QMul(aa(nS, yaw), q));
                q = QNorm(QMul(aa(fw0, tilt), q));
                q = QNorm(QMul(aa(lat0, 0.5f * tilt), q));
                const float ex[3] = {1.f, 0.f, 0.f}, ey[3] = {0.f, 1.f, 0.f}, ez[3] = {0.f, 0.f, 1.f};
                for (int k = 0; k < 3; k++) { dxv[k] = ex[k]; dyv[k] = ey[k]; upv[k] = ez[k]; }
                QRotVec(q, dxv[0], dxv[1], dxv[2]); QRotVec(q, dyv[0], dyv[1], dyv[2]); QRotVec(q, upv[0], upv[1], upv[2]);
                deck.q = q;
            }
            {
                const float top = kDeckTopOverFlipper + DeckKick(ax);
                for (int k = 0; k < 3; k++) deck.p[k] = tip0[k] - dxv[k] * ax - dyv[k] * ay - upv[k] * top;
            }
            // Same shoe-local anchor the snap and heel lift use, rather than a point projected onto board up.
            float anc[3];
            CHECK(TestShoeTipAnchor(base, rig, 0, anc));
            auto onDeck = [&](const float p[3], float& x, float& y, float& g) {
                const float d[3] = {p[0] - deck.p[0], p[1] - deck.p[1], p[2] - deck.p[2]};
                x = dot(d, dxv); y = dot(d, dyv); g = dot(d, upv) - kDeckTopOverFlipper - DeckKick(x);
            };
            auto surfN = [&](float x, float o[3]) { const float s = DeckKickSlope(x); for (int k = 0; k < 3; k++) o[k] = upv[k] - s * dxv[k]; norm(o); };
            // the sideways tilt (deg) of the shoe against the surface at the middle of its sole
            auto sideways = [&](const std::vector<FTr>& p) {
                float s[3] = {1.f, 0.f, 0.f};
                QRotVec(TrQ(p[lf]), s[0], s[1], s[2]);
                const float kv[3] = {p[lk].px - p[lf].px, p[lk].py - p[lf].py, p[lk].pz - p[lf].pz};
                if (dot(s, kv) < 0.f) for (float& x : s) x = -x;
                float f[3] = {p[lt].px - p[lf].px, p[lt].py - p[lf].py, p[lt].pz - p[lf].pz};
                { const float d = dot(f, s); for (int k = 0; k < 3; k++) f[k] -= d * s[k]; norm(f); }
                const float mid[3] = {p[lt].px - f[0] * 7.f, p[lt].py - f[1] * 7.f, p[lt].pz - f[2] * 7.f};
                float x, y, g;
                onDeck(mid, x, y, g);
                float nn[3];
                surfN(x, nn);
                { const float d = dot(nn, f); for (int k = 0; k < 3; k++) nn[k] -= d * f[k]; norm(nn); }
                float c[3];
                cross(s, nn, c);
                return std::atan2(dot(c, f), dot(s, nn)) * 57.29578f;
            };
            // heel up, the shoe pitches up to 60 deg and its forward nears the surface's normal, so the roll about it is
            // ill-defined: the sideways tilt is then the shoe's side axis (sole normal x forward) out of the surface's
            // plane, at the anchor's x (the point it stands on)
            auto sidewaysLifted = [&](const std::vector<FTr>& p, float xa) {
                float s[3] = {1.f, 0.f, 0.f};
                QRotVec(TrQ(p[lf]), s[0], s[1], s[2]);
                const float kv[3] = {p[lk].px - p[lf].px, p[lk].py - p[lf].py, p[lk].pz - p[lf].pz};
                if (dot(s, kv) < 0.f) for (float& x : s) x = -x;
                const float f[3] = {p[lt].px - p[lf].px, p[lt].py - p[lf].py, p[lt].pz - p[lf].pz};
                float L[3], nn[3];
                cross(s, f, L);
                norm(L);
                surfN(xa, nn);
                return std::asin(std::fmax(-1.f, std::fmin(1.f, dot(L, nn)))) * 57.29578f;
            };
            const float gballRaw = [&] { float x, y, g; const float b[3] = {base[lt].px, base[lt].py, base[lt].pz}; onDeck(b, x, y, g); return g; }();
            const float gball = kSoleOverDeck;   // 2026-12-05: contact (2026-12-07: kSoleOverDeck over it; gballRaw: the game's own, printed below when far off)
            (void)gballRaw;
            float ref[3] = {0.f, 0.f, 0.f}, sideRef = 0.f, refLift = 0.f;
            bool first = true;
            for (float lift : {0.f, 10.f, 30.f, 60.f}) {
                BoardFeet f; f.lift[0] = lift; f.turn[0] = 0.01f;   // the tiny turn starts the placement at lift 0
                std::vector<FTr> cs = base;
                CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck, nullptr, tm));
                const float full = D3(base[rig.thigh[0]], base[lk]) + D3(base[lk], base[lf]);
                if (D3(cs[rig.thigh[0]], cs[lf]) / full > 0.995f) { outOfReach++; if (lift == 0.f) lift0OutOfReach[tilt == 0.f ? 0 : tilt > 0.f ? 1 : 2]++; continue; }
                float a[3] = {anc[0], anc[1], anc[2]};
                QRotVec(TrQ(cs[lt]), a[0], a[1], a[2]);
                const float ap[3] = {cs[lt].px + a[0], cs[lt].py + a[1], cs[lt].pz + a[2]};
                float x, y, g;
                onDeck(ap, x, y, g);
                if (first) {
                    first = false;
                    ref[0] = x; ref[1] = y; ref[2] = g; refLift = lift;
                    sideRef = sidewaysLifted(cs, x);
                    {   // past the outline (79.5 x 20.5 cm, round ends) before the lift: the reference is then the first lifted one
                        const float e = std::fabs(x) - 29.5f, hw = e <= 0.f ? 10.25f : e >= 10.25f ? 0.f : std::sqrt(10.25f * 10.25f - e * e);
                        if (lift == 0.f && (std::fabs(x) > 39.75f || std::fabs(y) > hw + 0.01f)) { overEdge++; first = true; }
                    }
                    worstGap = std::fmax(worstGap, std::fabs(g - (gball - kTipSoleRise - TipHeelUpDrop(lift))));
                    const float bp[3] = {cs[lt].px, cs[lt].py, cs[lt].pz};
                    float bx, by, bg;
                    onDeck(bp, bx, by, bg);
                    // the ball sits on the deck only before the lift (heel up, it rises with the foot: 9.4 sin(lift / 2));
                    // when lift 0 is out of the leg's reach the first placement checked is a lifted one
                    if (lift == 0.f) worstGap = std::fmax(worstGap, std::fabs(bg - gball));
                    // Studio: the tilt against the surface; game: its change from the game's own
                    const float sw = std::fabs(sideways(cs) - (tm == SoleTilt::Kept ? sideways(base) : 0.f));
                    // on a nose / tail (the kick bends 23 deg over 2 cm) the pitch onto the slope shifts the measure (up to 3 deg)
                    if (lift == 0.f) (ax != 0.f ? worstSideKick : worstSide) = std::fmax(ax != 0.f ? worstSideKick : worstSide, sw);
                    worstSideBefore = std::fmax(worstSideBefore, std::fabs(sideways(base)));
                    if (sw > 1.f && checked < 400) std::printf("surface (%s): world %d yaw %.0f tilt %.0f at (%.0f, %.0f): sideways %.1f deg\n", mode ? "kept" : "flat", world, yaw, tilt, ax, ay, sw);
                } else {
                    // heel up: the lift adds no sideways tilt to the snapped shoe's (the lift turns about its side axis)
                    // (sizes compared: at 60 deg the "toward the knee" side of the sole normal can flip, and the sign with it)
                    worstSideLifted = std::fmax(worstSideLifted, std::fabs(std::fabs(sidewaysLifted(cs, ref[0])) - std::fabs(sideRef)));
                    // (heel up the tip sits TipHeelUpDrop lower: the height is compared with that taken off)
                    worstMove = std::fmax(worstMove, std::fmax(std::fabs(x - ref[0]), std::fmax(std::fabs(y - ref[1]), std::fabs(g + TipHeelUpDrop(lift) - (ref[2] + TipHeelUpDrop(refLift))))));
                }
                checked++;
            }
        }
    }
    std::printf("surface (%s): %d placements checked, %d out of the leg's reach; worst: sideways %.2f deg %s (game's own %.1f), height %.2f cm, anchor move %.3f cm\n",
                mode ? "kept" : "flat", checked, outOfReach, worstSide, mode ? "changed from the pose's own" : "against the surface", worstSideBefore, worstGap, worstMove);
    std::printf("surface (%s): sideways tilt added by the heel lift %.2f deg; before the lift out of reach by tilt 0 / 15 / -30: %d / %d / %d; tip past the outline before the lift %d; nose / tail: sideways %.2f deg\n",
                mode ? "kept" : "flat", worstSideLifted, lift0OutOfReach[0], lift0OutOfReach[1], lift0OutOfReach[2], overEdge, worstSideKick);
    CHECK(worstSide < 1.f);
    CHECK(worstSideKick < 3.f);
    CHECK(worstSideLifted < 2.f);
    CHECK(worstGap < 0.15f);
    CHECK(worstMove < 0.05f);
    CHECK(checked > 400);
    }
}

