// 2026-12-08 (owner: a Riding clip that keys the legs made pushing, crouching and landing go wild). The riding clip also
// plays during a push, a crouch or a landing that has no clip of its own (Player::Choose); there it now gives the legs back
// to the game (faded) and keeps the rest of the body. A clip made for that move keeps its legs.
#include "check.h"
#include "../src/clip.h"
#include "../src/player.h"
#include "../src/skeleton.h"
#include "../src/trick.h"
#include <cmath>
#include <memory>
#include <string>

namespace {
Clip ParseBase(const char* states) {
    // 40 deg about Z on the left thigh and on Spine1
    const std::string q = "[0,0,0.3420201,0.9396926]";
    const std::string txt = std::string(R"({"format":"sanim","version":1,"name":"r","trigger":{"states":[)") + states +
        R"(],"priority":0},"play":{"duration":1.0,"loop":true},"mode":"additive",
        "tracks":{"AMXX_L_Thigh":[{"t":0,"q":)" + q + R"(}],"AMXX_Spine1":[{"t":0,"q":)" + q + R"(}]}})";
    Clip c; std::string err;
    CHECK(ParseClip(txt, "r.sanim", c, err));
    c.blendIn = 0.05f;
    return c;
}
float AngleDeg(const Quat& q) { return 2.f * std::acos(std::fmin(1.f, std::fabs(q.w))) * 57.29578f; }

struct Rig {
    std::unique_ptr<Player> p = std::make_unique<Player>();
    std::vector<int> parent;
    std::vector<std::string> names = RefNames();
    std::vector<FTr> cs;
    int n = 0, thigh = -1, spine = -1;
    Rig() {
        const auto& s = RefSkeleton();
        n = (int)s.size();
        parent.resize(n);
        for (int i = 0; i < n; i++) parent[i] = s[i].parent;
        p->SetRig(parent.data(), n, RefMirror());
        std::vector<bool> leg(n);
        for (int i = 0; i < n; i++) leg[i] = IsLegBone(names[i]);
        p->SetLegBones(leg);
        for (int i = 0; i < n; i++) { if (names[i] == "AMXX_L_Thigh") thigh = i; if (names[i] == "AMXX_Spine1") spine = i; }
        cs.resize(n);
    }
    float Local(int b) const {
        const FTr& t = cs[b]; const FTr& pa = cs[parent[b]];
        return AngleDeg(QNorm(QMul(QInv(Quat{pa.qx, pa.qy, pa.qz, pa.qw}), Quat{t.qx, t.qy, t.qz, t.qw})));
    }
    // one frame in a base state; returns the left thigh's local angle
    float Frame(const ClipSet& set, const char* state) {
        for (auto& x : cs) x = FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0};
        GameState g{false, false, false, false, 0.5f};
        const std::string s = state;
        g.riding = s == "riding"; g.pushing = s == "pushing"; g.crouch = s == "crouch"; g.landing = s == "landing";
        g.running = s == "running"; g.grind = s == "grind";
        p->Apply(cs.data(), n, &set, g, 1.f / 60.f);
        return Local(thigh);
    }
};
}   // namespace

TEST(riding_clip_gives_the_legs_back_when_it_stands_in) {
    for (const char* st : {"pushing", "crouch", "landing"}) {
        Rig r;
        CHECK(r.thigh >= 0 && r.spine >= 0);
        if (r.thigh < 0 || r.spine < 0) return;
        ClipSet set; set.generation = 1;
        Clip c = ParseBase("\"Riding\"");
        std::string err;
        CHECK(BindClip(c, r.names, err));
        set.clips.push_back(c);
        float a = 0.f;
        for (int f = 0; f < 40; f++) a = r.Frame(set, "riding");
        CHECK(std::fabs(a - 40.f) < 0.5f);                    // riding: the clip's legs
        float prev = a, worstStep = 0.f;
        for (int f = 0; f < 40; f++) { a = r.Frame(set, st); worstStep = std::fmax(worstStep, std::fabs(a - prev)); prev = a; }
        std::printf("stand-in %s: thigh %.2f deg, spine %.2f deg, biggest step %.2f deg/frame\n", st, a, r.Local(r.spine), worstStep);
        CHECK(a < 0.5f);                                       // the game's legs
        CHECK(std::fabs(r.Local(r.spine) - 40.f) < 0.5f);     // the rest of the body still the clip's
        CHECK(worstStep < 8.f);                                // faded, no jump (40 deg over 0.2 s, eased)
        for (int f = 0; f < 40; f++) { a = r.Frame(set, "riding"); worstStep = std::fmax(worstStep, std::fabs(a - prev)); prev = a; }
        CHECK(std::fabs(a - 40.f) < 0.5f);                    // back on riding: the legs again
        CHECK(worstStep < 8.f);
    }
}

// owner, next test: stepping off the board went wild. Riding -> running: the riding layer is kept through a short gap
// then fades out; its legs go back to the game at once (faded), never pressed on the step off
TEST(riding_clip_gives_the_legs_back_when_stepping_off) {
    Rig r;
    if (r.thigh < 0) return;
    ClipSet set; set.generation = 1;
    Clip c = ParseBase("\"Riding\"");
    std::string err;
    CHECK(BindClip(c, r.names, err));
    set.clips.push_back(c);
    float a = 0.f;
    for (int f = 0; f < 40; f++) a = r.Frame(set, "riding");
    CHECK(std::fabs(a - 40.f) < 0.5f);
    float prev = a, worstStep = 0.f, at15 = 0.f;
    for (int f = 0; f < 60; f++) {
        a = r.Frame(set, "running");
        worstStep = std::fmax(worstStep, std::fabs(a - prev)); prev = a;
        if (f == 14) at15 = a;
    }
    std::printf("stepping off: thigh %.2f deg after 0.25 s, %.2f deg after 1 s, biggest step %.2f deg/frame\n", at15, a, worstStep);
    CHECK(at15 < 1.f);       // the legs went back within 0.25 s
    CHECK(a < 0.5f);
    CHECK(worstStep < 8.f);
}

TEST(a_clip_made_for_the_move_keeps_its_legs) {
    Rig r;
    if (r.thigh < 0) return;
    ClipSet set; set.generation = 1;
    Clip c = ParseBase("\"Riding\",\"Pushing\"");
    std::string err;
    CHECK(BindClip(c, r.names, err));
    set.clips.push_back(c);
    float a = 0.f;
    for (int f = 0; f < 40; f++) a = r.Frame(set, "pushing");
    CHECK(std::fabs(a - 40.f) < 0.5f);
}

// review 2026-12-08: a grind clip fading out while the skater lands keeps its legs as long as the rest of its body (only
// ground clips give the legs back)
TEST(a_grind_clip_fading_out_on_landing_keeps_its_legs) {
    Rig r;
    if (r.thigh < 0 || r.spine < 0) return;
    ClipSet set; set.generation = 1;
    Clip c = ParseBase("\"Grind\"");
    std::string err;
    CHECK(BindClip(c, r.names, err));
    set.clips.push_back(c);
    float a = 0.f;
    for (int f = 0; f < 40; f++) a = r.Frame(set, "grind");
    CHECK(std::fabs(a - 40.f) < 0.5f);
    float worst = 0.f;
    for (int f = 0; f < 30; f++) { a = r.Frame(set, "landing"); worst = std::fmax(worst, std::fabs(a - r.Local(r.spine))); }
    std::printf("grind out on landing: thigh vs spine at most %.2f deg apart\n", worst);
    CHECK(worst < 0.5f);
}
