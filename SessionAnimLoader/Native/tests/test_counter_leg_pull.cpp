// 2026-12-07 (owner, InwardHeel): play.counterLegPull. The game pulls its own leg about 45 % toward the pose we showed,
// so with this per-clip switch the player plays additive LEG keys at 55 % of their angle. Off / absent: as before.
#include "check.h"
#include "../src/clip.h"
#include "../src/player.h"
#include "../src/skeleton.h"
#include "../src/trick.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <memory>
#include <string>

namespace {
Clip ParsePull(const std::string& playExtra, const char* mode = "additive") {
    // 40 deg about Z on the left thigh and on Spine1
    const std::string q = "[0,0,0.3420201,0.9396926]";
    const std::string txt = R"({"format":"sanim","version":1,"name":"c","trigger":{"states":["Trick"],"priority":0},
        "play":{"duration":1.0,"loop":false,"legsAfterCatch":true)" + playExtra + R"(},"mode":")" + mode +
        R"(","tracks":{"AMXX_L_Thigh":[{"t":0,"q":)" + q + R"(}],"AMXX_Spine1":[{"t":0,"q":)" + q + R"(}]}})";
    Clip c; std::string err;
    CHECK(ParseClip(txt, "c.sanim", c, err));
    return c;
}
float AngleDeg(const Quat& q) { return 2.f * std::acos(std::fmin(1.f, std::fabs(q.w))) * 57.29578f; }
// local angles of the left thigh and Spine1 after the layer is fully in (game pose: identity)
void Played(const Clip& clip, float& thigh, float& spine) {
    auto p = std::make_unique<Player>();
    const auto& s = RefSkeleton();
    const int n = (int)s.size();
    std::vector<int> parent(n);
    for (int i = 0; i < n; i++) parent[i] = s[i].parent;
    p->SetRig(parent.data(), n, RefMirror());
    std::vector<bool> leg(n);
    const auto names = RefNames();
    for (int i = 0; i < n; i++) leg[i] = IsLegBone(names[i]);
    p->SetLegBones(leg);
    ClipSet set; set.generation = 1;
    Clip c = clip;
    c.blendIn = 0.05f;
    std::string err;
    CHECK(BindClip(c, names, err));
    set.clips.push_back(c);
    std::vector<FTr> cs(n);
    for (int f = 0; f < 30; f++) {
        for (auto& x : cs) x = FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0};
        GameState g{false, false, false, false, 0.5f};
        g.kickflip = true; g.popSerial = 1; g.trickPhase = 2;
        p->Apply(cs.data(), n, &set, g, 1.f / 60.f);
    }
    auto local = [&](const char* name) {
        int b = -1;
        for (int i = 0; i < n; i++) if (names[i] == name) b = i;
        CHECK(b >= 0);
        if (b < 0) return 0.f;
        const FTr& t = cs[b]; const FTr& pa = cs[parent[b]];
        return AngleDeg(QNorm(QMul(QInv(Quat{pa.qx, pa.qy, pa.qz, pa.qw}), Quat{t.qx, t.qy, t.qz, t.qw})));
    };
    thigh = local("AMXX_L_Thigh");
    spine = local("AMXX_Spine1");
}
}

TEST(counter_leg_pull_field_is_optional_and_round_trips) {
    const Clip off = ParsePull("");
    CHECK(!off.counterLegPull);
    CHECK(ClipToJson(off).find("counterLegPull") == std::string::npos);   // older files are written unchanged
    const Clip on = ParsePull(",\"counterLegPull\":true");
    CHECK(on.counterLegPull);
    Clip again; std::string err;
    CHECK(ParseClip(ClipToJson(on), "c.sanim", again, err) && again.counterLegPull);
}

TEST(counter_leg_pull_plays_leg_keys_at_55_percent) {
    float thighOff = 0, spineOff = 0, thighOn = 0, spineOn = 0;
    Played(ParsePull(""), thighOff, spineOff);
    Played(ParsePull(",\"counterLegPull\":true"), thighOn, spineOn);
    CHECK(std::fabs(thighOff - 40.f) < 0.5f);
    CHECK(std::fabs(spineOff - 40.f) < 0.5f);
    CHECK(std::fabs(thighOn - 22.f) < 0.5f);    // 40 x 0.55
    CHECK(std::fabs(spineOn - 40.f) < 0.5f);    // not a leg bone: unchanged
}

// 2026-12-12 (owner): never ticked by Studio; offered only on clips that still have leg keys
TEST(counter_leg_pull_is_off_unless_chosen) {
    EditorDoc d;
    FigureVariant v; v.state = ST_Trick; v.trick = "InwardHeel";
    d.NewClip(v);
    CHECK(!d.clip().counterLegPull);
    CHECK(!d.HasLegKeys());
    Track tr; tr.bone = "AMXX_L_Thigh"; tr.keys.push_back(Key{0.f, Quat{0, 0, 0, 1}, true});
    d.clip().tracks.push_back(tr);
    CHECK(d.HasLegKeys());
    d.SetCounterLegPull(true);
    CHECK(d.clip().counterLegPull);
    d.Undo();
    CHECK(!d.clip().counterLegPull);
    // an older clip file without the field stays off
    CHECK(!ParsePull("").counterLegPull);
}

// 2026-12-07 (review): a frozen layer (clip reloaded, removed, stance changed, trick over) has no clip any more; it kept
// playing its leg keys at full strength during its fade out, a leg pop of about 1.8 times
TEST(counter_leg_pull_kept_while_the_layer_fades_out) {
    auto p = std::make_unique<Player>();
    const auto& s = RefSkeleton();
    const int n = (int)s.size();
    std::vector<int> parent(n);
    for (int i = 0; i < n; i++) parent[i] = s[i].parent;
    p->SetRig(parent.data(), n, RefMirror());
    std::vector<bool> leg(n);
    const auto names = RefNames();
    for (int i = 0; i < n; i++) leg[i] = IsLegBone(names[i]);
    p->SetLegBones(leg);
    int thigh = -1;
    for (int i = 0; i < n; i++) if (names[i] == "AMXX_L_Thigh") thigh = i;
    CHECK(thigh >= 0);
    if (thigh < 0) return;
    ClipSet set; set.generation = 1;
    Clip c = ParsePull(",\"counterLegPull\":true");
    c.blendIn = 0.05f;
    std::string err;
    CHECK(BindClip(c, names, err));
    set.clips.push_back(c);
    ClipSet gone; gone.generation = 2;   // the clip removed: its layer is frozen and fades out
    std::vector<FTr> cs(n);
    auto frame = [&](const ClipSet* cur) {
        for (auto& x : cs) x = FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0};
        GameState g{false, false, false, false, 0.5f};
        g.kickflip = true; g.popSerial = 1; g.trickPhase = 2;
        p->Apply(cs.data(), n, cur, g, 1.f / 60.f);
        const FTr& t = cs[thigh]; const FTr& pa = cs[parent[thigh]];
        return AngleDeg(QNorm(QMul(QInv(Quat{pa.qx, pa.qy, pa.qz, pa.qw}), Quat{t.qx, t.qy, t.qz, t.qw})));
    };
    float a = 0.f;
    for (int f = 0; f < 30; f++) a = frame(&set);
    CHECK(std::fabs(a - 22.f) < 0.5f);
    float worst = 0.f;
    for (int f = 0; f < 30; f++) worst = std::fmax(worst, frame(&gone));
    CHECK(worst < 22.5f);   // never above the 55 % it had while playing (was up to 40 deg)
}

TEST(counter_leg_pull_leaves_replace_clips_alone) {
    float thighOff = 0, spine = 0, thighOn = 0;
    Played(ParsePull("", "replace"), thighOff, spine);
    Played(ParsePull(",\"counterLegPull\":true", "replace"), thighOn, spine);
    CHECK(std::fabs(thighOn - thighOff) < 0.1f);
}
