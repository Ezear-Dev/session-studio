// 2026-12-06 (owner): pull handles for the back, the neck and the head
#include "check.h"
#include "../src/figure.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>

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
        for (int b = 0; b < 70; b++) r.frames.push_back(b == Idx("AMXX_L_Calf") || b == Idx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);   // knees bent
    }
    if (!d.LoadFigure(FigureToJson(r), v, err)) return false;
    d.NewClip(v);
    return true;
}
// pulls the joint of the handle on "bone" 8 cm sideways to where it is
void Pull(const char* bone, const char* joint, std::initializer_list<const char*> keyed, uint32_t state, float pelvisDown = 0.f) {
    EditorDoc d;
    CHECK(Open(d, state));
    if (pelvisDown != 0.f) d.clip().pelvis.push_back(PosKey{0.f, {0, 0, -pelvisDown}, true});
    int r, u, f, h;
    CHECK(d.IkHandle(Idx(bone), r, u, f, h) == IkJoint::Spine && h == Idx(joint));
    std::vector<FTr> a, b;
    d.ComponentPose(0.5f, a, false);
    const int j = Idx(joint), pelvis = Idx("AMXX_Pelvis"), foot = Idx("AMXX_L_Foot");
    // a point the chain can reach: the joint, moved across the line to its parent
    const int base = d.skeleton().parents[Idx(bone)];
    float arm[3] = {a[j].px - a[base].px, a[j].py - a[base].py, a[j].pz - a[base].pz};
    float side[3] = {arm[1], -arm[0], 0.f};
    if (std::fabs(side[0]) + std::fabs(side[1]) < 1e-3f) { side[0] = 0.f; side[1] = arm[2]; side[2] = -arm[1]; }
    const float l = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
    const float target[3] = {a[j].px + side[0] / l * 3.f, a[j].py + side[1] / l * 3.f, a[j].pz + side[2] / l * 3.f};
    const float before = std::sqrt(9.f);
    d.IkBegin(Idx(bone), 0.5f);
    CHECK(d.IkMoveJoint(Idx(bone), target, false, false, 0.5f));
    d.IkEnd();
    d.CommitKey(0.5f);
    d.ComponentPose(0.5f, b, false);
    const float dx = b[j].px - target[0], dy = b[j].py - target[1], dz = b[j].pz - target[2];
    CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) < before * 0.4f);
    CHECK(D(a[pelvis], b[pelvis]) < 0.01f && D(a[foot], b[foot]) < 0.05f);   // pelvis and feet stay
    CHECK(std::string(bone).find("Spine") == std::string::npos || !d.clip().pelvisRot.empty());   // the pelvis takes its share
    for (const char* k : keyed) CHECK(d.TrackOf(Idx(k)) != nullptr);
}
}   // namespace

TEST(spine_pull_bends_the_back_over_three_bones) {
    for (const uint32_t state : {(uint32_t)ST_Trick, (uint32_t)ST_Grind, (uint32_t)ST_Manual})
        Pull("AMXX_Spine3", "AMXX_Neck", {"AMXX_Spine1", "AMXX_Spine2", "AMXX_Spine3"}, state);
    Pull("AMXX_Spine2", "AMXX_Spine3", {"AMXX_Spine1", "AMXX_Spine2"}, ST_Grind);
}

TEST(spine_pull_on_neck_and_head_tilts_them) {
    Pull("AMXX_Head", "AMXX_Head", {"AMXX_Neck", "AMXX_Head"}, ST_Trick);
    Pull("AMXX_Neck", "AMXX_Head", {"AMXX_Neck", "AMXX_Head"}, ST_Grind, 10.f);
}

TEST(pelvis_turn_keeps_the_feet_and_is_saved) {
    EditorDoc d;
    CHECK(Open(d, ST_Grind));
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    const float rot[3] = {0.f, 15.f, 10.f};
    CHECK(d.SetPelvisRot(rot, 0.f));
    d.ComponentPose(0.f, b, false);
    for (const char* f : {"AMXX_L_Foot", "AMXX_R_Foot"}) CHECK(D(a[Idx(f)], b[Idx(f)]) < 0.05f);
    CHECK(D(a[Idx("AMXX_Head")], b[Idx("AMXX_Head")]) > 3.f);
    CHECK(std::fabs(D(a[Idx("AMXX_L_Thigh")], a[Idx("AMXX_L_Calf")]) - D(b[Idx("AMXX_L_Thigh")], b[Idx("AMXX_L_Calf")])) < 0.01f);
    std::string err;
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(!text.empty() && ParseClip(text, "g", back, err) && back.pelvisRot.size() == 1);
    CHECK(ClipToJson(back) == text);
    float v[3];
    QuatRotVec(RotVecQuat(rot), v);
    CHECK_NEAR(v[1], 15.0, 0.05);
}

// on the owner's BS Smith recording (a real skater): each back handle reaches, the pelvis takes its share, the bones
// turn the same way (no zig-zag, no twist along themselves)
TEST(spine_pulls_on_a_real_skater_bend_smoothly) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p) { std::string o; FILE* in = std::fopen(p.c_str(), "rb"); if (!in) return o; char b[65536]; for (size_t n; (n = std::fread(b, 1, sizeof(b), in)) > 0;) o.append(b, n); std::fclose(in); return o; };
    const std::string skel = read(dir + "_skeleton.json"), fig = read(dir + "_figures/Grind-BS_Smith_RGS_regular.json");
    if (skel.empty() || fig.empty()) return;
    for (const char* bone : {"AMXX_Spine1", "AMXX_Spine2", "AMXX_Spine3"}) {
        EditorDoc d;
        std::string err;
        FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
        CHECK(d.LoadSkeleton(skel, err) && d.LoadFigure(fig, v, err));
        d.NewClip(v);
        d.clip().pelvis.push_back(PosKey{0.f, {3.f, 3.f, -9.f}, true});
        auto at = [&](const char* n) { const auto& names = d.skeleton().names; for (int i = 0; i < (int)names.size(); i++) if (names[i] == n) return i; return -1; };
        int r, u, f, joint;
        CHECK(d.IkHandle(at(bone), r, u, f, joint) == IkJoint::Spine);
        std::vector<FTr> a, b;
        d.ComponentPose(0.f, a, false);
        const float target[3] = {a[joint].px + 5.f, a[joint].py + 3.f, a[joint].pz};
        const float start = std::sqrt(34.f);
        d.IkBegin(at(bone), 0.f);
        CHECK(d.IkMoveJoint(at(bone), target, false, false, 0.f));
        d.IkEnd();
        d.CommitKey(0.f);
        d.ComponentPose(0.f, b, false);
        const float dx = b[joint].px - target[0], dy = b[joint].py - target[1], dz = b[joint].pz - target[2];
        const float miss = std::sqrt(dx * dx + dy * dy + dz * dz);
        std::printf("spine pull on %s: %.1f cm asked, %.1f cm left\n", bone, start, miss);
        CHECK(miss < 0.7f * start);
        CHECK(D(a[at("AMXX_L_Foot")], b[at("AMXX_L_Foot")]) < 0.1f);
        CHECK(!d.clip().pelvisRot.empty());
        for (auto& tr : d.clip().tracks) {   // the part of each bone's change that is a turn about its own length (its X)
            const Quat q = tr.keys.back().q;
            const float twist = 2.f * std::atan2(std::fabs(q.x), std::fabs(q.w)) * 57.29578f;
            std::printf("  %s: twist %.1f deg\n", tr.bone.c_str(), twist);
            CHECK(twist < 8.f);
        }
    }
}
