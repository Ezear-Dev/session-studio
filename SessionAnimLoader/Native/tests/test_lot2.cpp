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
    BoardPose deck;   // a tilted deck under the left foot
    deck.q = QFromRotatorDeg(12.f, 30.f, 0.f);
    deck.p[0] = base[lf].px; deck.p[1] = base[lf].py; deck.p[2] = base[lf].pz - 12.f;
    auto axis = [](Quat q, int i, float o[3]) { o[0] = i == 0; o[1] = i == 1; o[2] = i == 2; QRotVec(q, o[0], o[1], o[2]); };
    float up[3], dx[3], dy[3];
    axis(deck.q, 2, up); axis(deck.q, 0, dx); axis(deck.q, 1, dy);
    auto rel = [&](const FTr& t, const float a[3]) { return (t.px - deck.p[0]) * a[0] + (t.py - deck.p[1]) * a[1] + (t.pz - deck.p[2]) * a[2]; };
    BoardFeet f;
    f.slide[0][0] = 8.f; f.slide[0][1] = 6.f; f.turn[0] = 30.f;
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
    {   // snapped: the heel (under the ankle, at the toe bone's level) 1.6 cm over the deck's top (2.3 over the Flipper)
        const float h = rel(cs[lf], up) - rel(cs[rig.toe[0]], up), x = rel(cs[lf], dx);
        CHECK_NEAR(rel(cs[lf], up) - h - 2.3f - DeckKick(x), 1.6, 0.15);
    }
    float fx0[3], fx1[3];
    axis(TrQ(base[lf]), 0, fx0); axis(TrQ(cs[lf]), 0, fx1);
    CHECK_NEAR(fx0[0] * up[0] + fx0[1] * up[1] + fx0[2] * up[2], fx1[0] * up[0] + fx1[1] * up[1] + fx1[2] * up[2], 1e-3);   // same tilt
    float sl[2];
    const float target[3] = {cs[lf].px, cs[lf].py, cs[lf].pz};
    FootSlideToward(base.data(), rig, 0, target, sl, &deck);
    std::vector<FTr> again = base;
    BoardFeet g; g.slide[0][0] = sl[0]; g.slide[0][1] = sl[1]; g.turn[0] = 30.f;
    ApplyBoardFeet(again.data(), n, rig, g, &deck);
    CHECK_NEAR(D(again[lf], cs[lf]), 0.0, 0.05);   // the handle finds a slide that lands there
    CHECK_NEAR(FootTurnOf(base.data(), rig, 0, TrQ(cs[lf]), &deck), 30.0, 0.1);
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
    // heel up 30: the ankle rises, the shoe's tip (4.5 cm past the toe bone) stays, the toes bend 15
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
    CHECK_NEAR(2.0 * std::acos(std::fmin(1.0, std::fabs((double)dt.w))) * 57.29578, 15.0, 0.1);   // the toes bend half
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
    // the heel, the ball and the tip are snapped onto the deck's surface, the kick included (1.6 cm over its top)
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
    CHECK_NEAR(s1[0][1], 3.9, 0.15);   // heel, ball and tip snapped 1.6 cm over the deck's top (2.3 over the Flipper)
    CHECK_NEAR(s1[1][1], 3.9, 0.15);
    CHECK_NEAR(s1[2][1], 3.9, 0.15);
    // the same after a turn of 50 degrees with that slide: the toes swing over another part of the deck
    BoardFeet tf = f; tf.turn[0] = 50.f;
    std::vector<FTr> ct = base;
    CHECK(ApplyBoardFeet(ct.data(), n, rig, tf, &deck));
    shoe(ct, s1);
    CHECK_NEAR(s1[0][1], 3.9, 0.15);   // heel, ball and tip snapped 1.6 cm over the deck's top (2.3 over the Flipper)
    CHECK_NEAR(s1[1][1], 3.9, 0.15);
    CHECK_NEAR(s1[2][1], 3.9, 0.15);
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
    for (float s0 : {-30.f, 30.f}) for (float s1 : {-30.f, 30.f}) {
        BoardFeet f; f.lift[0] = 30.f; f.slide[0][0] = s0; f.slide[0][1] = s1;
        std::vector<FTr> cs = base;
        CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
        float fw[3] = {cs[lt].px - cs[lf].px, cs[lt].py - cs[lf].py, cs[lt].pz - cs[lf].pz};
        const float fu = fw[0] * up[0] + fw[1] * up[1] + fw[2] * up[2];
        for (int k = 0; k < 3; k++) fw[k] -= fu * up[k];
        const float l = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
        float x = 0.f, y = 0.f;
        for (int k = 0; k < 3; k++) { const float t = (&cs[lt].px)[k] + fw[k] / l * 9.4f - deck.p[k]; x += t * dx[k]; y += t * dy[k]; }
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
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) { cs = base; pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f); pl->PostApply(cs.data(), n); }
    std::vector<FTr> free = base;
    BoardFeet f = c.boardFeet;
    ApplyBoardFeet(free.data(), n, rig, f, nullptr);
    CHECK_NEAR(D(cs[rig.foot[0]], free[rig.foot[0]]), 0.0, 0.05);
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
    // the middle of the sole 12 cm toward the nose, on the flat part
    for (int k = 0; k < 3; k++) deck.p[k] = (&base[lt].px)[k] - fw[k] * 7.f - dx[k] * 12.f - up[k] * 4.f;
    const float target[3] = {base[lf].px + dx[0] * 18.f, base[lf].py + dx[1] * 18.f, base[lf].pz + dx[2] * 18.f};   // to 30: on the kick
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
