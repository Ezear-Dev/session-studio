// 2026-12-06: defects found by the code review of the grind / pelvis work
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>

namespace {
int Idx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float D(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
bool Open(EditorDoc& d, uint32_t state) {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    std::string err;
    if (!d.LoadSkeleton(SkeletonToJson(s), err)) return false;
    FigureVariant v; v.state = state; v.trick = state == ST_Trick ? "KickFlip" : state == ST_Grind ? "BS_Smith" : "";
    FigureRec r; r.figure = FigureKey(v); r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == Idx("AMXX_L_Calf") || b == Idx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
    }
    if (!d.LoadFigure(FigureToJson(r), v, err)) return false;
    d.NewClip(v);
    return true;
}
const float kTurn[3] = {0.f, 20.f, 15.f};
}   // namespace

TEST(review_held_pose_keeps_the_other_foot_attached) {
    EditorDoc d;
    CHECK(Open(d, ST_Grind));
    d.SetHold(false, 0.f);
    d.clip().boardFeet.placed[0] = true;
    d.BoardFootTurnBy(1, 10.f, 0.5f);
    d.SetHold(true, 0.5f);
    CHECK(d.clip().boardFeet.placed[0] && d.clip().boardFeet.turn[1] == 10.f);
}

TEST(review_discard_gives_the_pelvis_turn_back) {
    EditorDoc d;
    CHECK(Open(d, ST_Grind));
    std::vector<FTr> a;
    d.ComponentPose(0.f, a, false);
    const int j = Idx("AMXX_Spine3"), bone = Idx("AMXX_Spine2");
    const float target[3] = {a[j].px + 3.f, a[j].py + 3.f, a[j].pz};
    d.IkBegin(bone, 0.f);
    CHECK(d.IkMoveJoint(bone, target, false, false, 0.f));
    d.IkEnd();
    CHECK(!d.clip().pelvisRot.empty());
    d.DiscardPending();
    CHECK(d.clip().pelvisRot.empty() && !d.HasPending());
    // once keyed, a later discard leaves it
    d.IkBegin(bone, 0.f);
    CHECK(d.IkMoveJoint(bone, target, false, false, 0.f));
    d.IkEnd();
    d.CommitKey(0.f);
    d.DiscardPending();
    CHECK(!d.clip().pelvisRot.empty());
}

TEST(review_free_knee_with_the_pelvis_moved_does_not_jump) {
    EditorDoc d;
    CHECK(Open(d, ST_Trick));
    d.clip().pelvis.push_back(PosKey{0.f, {4.f, 3.f, -9.f}, true});
    CHECK(d.SetPelvisRot(kTurn, 0.5f));
    const int knee = Idx("AMXX_L_Calf");
    std::vector<FTr> a, b;
    d.ComponentPose(0.5f, a, false);
    const float target[3] = {a[knee].px, a[knee].py, a[knee].pz};
    d.IkBegin(knee, 0.5f);
    CHECK(d.IkMoveJoint(knee, target, false, false, 0.5f));
    d.IkEnd();
    d.ComponentPose(0.5f, b, false);
    CHECK(D(a[knee], b[knee]) < 1.f);
}

TEST(review_ring_pose_has_the_pelvis_turn) {
    EditorDoc d;
    CHECK(Open(d, ST_Grind));
    CHECK(d.SetPelvisRot(kTurn, 0.f));
    std::vector<FTr> shown, ring;
    d.ComponentPose(0.f, shown, false);
    d.RingPose(0.f, ring, false);
    for (const char* n : {"AMXX_Spine3", "AMXX_L_UpperArm", "AMXX_Head"})
        CHECK(std::fabs(QDot(TrQ(shown[Idx(n)]), TrQ(ring[Idx(n)]))) > 0.9999f);
}

TEST(review_pelvis_turn_follows_the_locked_end_and_the_copy) {
    EditorDoc d;
    CHECK(Open(d, ST_Trick));
    d.SetHasLandingCover(false);
    CHECK(d.LockEnds());
    CHECK(d.SetPelvisRot(kTurn, 0.4f));
    d.ApplyEndLock();
    float v[3];
    d.PelvisRot(d.clip().duration, v);
    CHECK(std::fabs(v[1]) < 0.01f && std::fabs(v[2]) < 0.01f);
    CHECK(!d.LockedAt(0.4f) && d.LockedAt(d.clip().duration));
    // a shorter clip keeps no key past its end
    d.SetDuration(0.7f);
    std::string err;
    CHECK(!d.SaveText(err).empty());
    // copy the pelvis keys, paste them later
    EditorDoc g;
    CHECK(Open(g, ST_Grind));
    g.SetHold(false, 0.f);
    CHECK(g.SetPelvisRot(kTurn, 0.5f));
    g.BoardFootTurnBy(0, 25.f, 0.5f);
    CHECK(g.CopyKeys({EditorDoc::KeyRef{{}, 0.5f}}) == 1);
    g.Paste(1.5f);
    g.PelvisRot(1.5f, v);
    CHECK_NEAR(v[1], 20.0, 0.1);
    CHECK_NEAR(g.FeetAt(1.5f).turn[0], 25.0, 0.1);
    CHECK(g.CopyPose(0.5f, -1) > 0);
    g.Paste(2.0f);
    g.PelvisRot(2.0f, v);
    CHECK_NEAR(v[1], 20.0, 0.1);
    CHECK_NEAR(g.FeetAt(2.0f).turn[0], 25.0, 0.1);
}

TEST(review_old_landing_split_cuts_the_pelvis_turn) {
    Clip t;
    std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Trick"],"trick":"KickFlip"},"play":{"duration":2,"loop":false,"landing":1,"groundAt":1},"tracks":{},"pelvisRot":[{"t":0,"rot":[0,0,0]},{"t":1.5,"rot":[0,10,0]}]})", "k", t, err));
    Clip air, land;
    CHECK(SplitLandingPart(t, air, land));
    CHECK(!air.pelvisRot.empty() && air.pelvisRot.back().t <= air.duration + 1e-3f);
    CHECK(!land.pelvisRot.empty() && land.pelvisRot.back().t <= land.duration + 1e-3f);
}
