// 2026-12-06 (owner: "foot / hand stays in place" and "keeps its orientation" did not hold when pulling a knee / elbow)
#include "check.h"
#include "../src/clip.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>

namespace {
float D(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
float Turned(const FTr& a, const FTr& b) { return 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(TrQ(a), TrQ(b))))) * 57.29578f; }
std::string Read(const std::string& name) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    std::string o;
    FILE* in = std::fopen((dir + name).c_str(), "rb");
    if (!in) return o;
    char b[65536];
    for (size_t n; (n = std::fread(b, 1, sizeof(b), in)) > 0;) o.append(b, n);
    std::fclose(in);
    return o;
}
// pulls the middle joint (knee / elbow) 8 cm aside with both options on, keys it, and looks at the end joint
void PullMid(const char* mid, const char* end, bool freeFoot, bool pelvisMoved, uint32_t state) {
    EditorDoc d;
    std::string err;
    FigureVariant v; v.state = state;
    v.trick = state == ST_Grind ? "BS_Smith" : "";
    const std::string skel = Read("_skeleton.json"), fig = Read("_figures/Grind-BS_Smith_RGS_regular.json");
    if (skel.empty() || fig.empty()) return;
    v.state = freeFoot ? ST_Trick : ST_Grind; v.trick = "BS_Smith";   // 2026-12-08: free feet are a trick's now
    CHECK(d.LoadSkeleton(skel, err) && d.LoadFigure(fig, v, err));
    d.NewClip(v);
    if (freeFoot) SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    auto at = [&](const char* n) { const auto& names = d.skeleton().names; for (int i = 0; i < (int)names.size(); i++) if (names[i] == n) return i; return -1; };
    if (pelvisMoved) {
        d.clip().pelvis.push_back(PosKey{0.f, {3.f, 3.f, -9.f}, true});
        const float rot[3] = {0.f, 8.f, 6.f};
        d.SetPelvisRot(rot, 0.f);
    }
    if (freeFoot) { d.SetFeetSnap(false, 0.f); d.SetFeetSnap(true, 0.f); d.SetFeetSnap(false, 0.f); d.SetPending(at("AMXX_L_Thigh"), d.Edited(at("AMXX_L_Thigh"), 0.f)); d.CommitKey(0.f); d.SetFeetSnap(true, 0.f);
        d.clip().boardFeet.placed[0] = false;   // 2026-12-07: ticked again, a keyed foot on the deck is attached; this test wants it free
        CHECK(d.FreeSide(0, 0.f)); }
    d.SetEditTime(0.f);
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    const int m = at(mid), e = at(end);
    const float target[3] = {a[m].px + 6.f, a[m].py + 6.f, a[m].pz};
    d.IkBegin(m, 0.f);
    CHECK(d.IkMoveJoint(m, target, true, true, 0.f));
    d.IkEnd();
    d.CommitKey(0.f);
    d.ComponentPose(0.f, b, false);
    std::printf("keep end: %s free %d pelvis %d: end moved %.2f cm, turned %.1f deg, mid moved %.2f cm\n", mid, freeFoot ? 1 : 0, pelvisMoved ? 1 : 0, D(a[e], b[e]), Turned(a[e], b[e]), D(a[m], b[m]));
    CHECK(D(a[e], b[e]) < 0.3f);
    CHECK(Turned(a[e], b[e]) < 1.5f);
    CHECK(D(a[m], b[m]) > 1.f);
}
}   // namespace

TEST(keep_end_when_pulling_an_elbow) {
    PullMid("AMXX_L_Forearm", "AMXX_L_Hand", false, false, ST_Grind);
    PullMid("AMXX_R_Forearm", "AMXX_R_Hand", false, true, ST_Grind);
}

TEST(keep_end_when_pulling_a_knee) {
    PullMid("AMXX_L_Calf", "AMXX_L_Foot", true, false, ST_Grind);
    PullMid("AMXX_L_Calf", "AMXX_L_Foot", true, true, ST_Grind);
}
