// 2026-12-10 (owner: "one square frame for the rings that follows the tilt of the sole"): FootRingFrame on the owner's
// clips. A missing clip is reported as SKIPPED, never counted as passed. Only the frame is tested, not the app's rings.
#include "check.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
const std::string kRingDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadRing(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool OpenRing(EditorDoc& d, const char* name) {
    std::string skel, text, fig, err;
    if (!ReadRing(kRingDir + "_skeleton.json", skel) || !ReadRing(kRingDir + name, text)) return false;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return ReadRing(kRingDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, name, err);
}
Quat FootQ(const std::vector<FTr>& cs, int b) { return Quat{cs[b].qx, cs[b].qy, cs[b].qz, cs[b].qw}; }
void AxisOf(Quat q, int i, float o[3]) { o[0] = i == 0; o[1] = i == 1; o[2] = i == 2; QRotVec(q, o[0], o[1], o[2]); }
float Between(const float a[3], const float b[3]) {
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    return std::acos(std::max(-1.f, std::min(1.f, d))) * 57.29578f;
}
float Apart(Quat a, Quat b) {   // degrees between two rotations
    const Quat d = QNorm(QMul(QInv(a), b));
    return 2.f * std::acos(std::min(1.f, std::fabs(d.w))) * 57.29578f;
}
// the axis the foot turns about when value (0 turn, 1 roll, 2 lift) grows by 1 deg from f
bool RealAxis(const EditorDoc& d, const PelvisRig& r, float t, int s, const BoardFeet& f, int value, float out[3]) {
    BoardFeet g = f;
    (value == 0 ? g.turn[s] : value == 1 ? g.roll[s] : g.lift[s]) += 1.f;
    std::vector<FTr> a, b;
    d.ComponentPoseWithFeet(t, f, a);
    d.ComponentPoseWithFeet(t, g, b);
    const Quat q = QNorm(QMul(FootQ(b, r.foot[s]), QInv(FootQ(a, r.foot[s]))));
    const float sg = q.w < 0.f ? -1.f : 1.f, l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (l < 1e-4f) return false;
    out[0] = sg * q.x / l; out[1] = sg * q.y / l; out[2] = sg * q.z / l;
    return true;
}
struct RingCase { const char* name; int side; float t; bool seated; };
}

TEST(foot_ring_frame_follows_the_shown_sole) {
    const RingCase cases[] = {{"Treflip_RGS_regular_9.sanim", 1, 0.15f, false}, {"KickFlip_RGS_regular_7.sanim", 0, 0.40f, false},
                              {"Manual_RGS_regular.sanim", 0, 0.05f, true}, {"Grind-BS_Smith_RGS_regular.sanim", 0, 0.05f, true}};
    int ran = 0, skipped = 0;
    for (const RingCase& c : cases) {
        EditorDoc d;
        if (!OpenRing(d, c.name)) { std::printf("SKIPPED ring frame: %s (clip, skeleton or recording missing)\n", c.name); skipped++; continue; }
        ran++;
        const PelvisRig r = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size());
        const int s = c.side;
        std::vector<FTr> game;
        BoardFeet none = d.FeetAt(c.t);
        none.knee[s] = none.turn[s] = none.roll[s] = none.lift[s] = none.rise[s] = none.slide[s][0] = none.slide[s][1] = 0.f;
        none.placed[s] = false;
        d.ComponentPoseWithFeet(c.t, none, game);
        BoardFeet base = none;
        base.slide[s][0] = 1e-3f;   // the side is placed, its values zero
        // the preview keeps one instant's seat weights for the poses tried with other values: they must be those of a
        // placed foot, or the poses below are seated by their gap alone (pose of an unplaced foot, left in that cache)
        float seat[2] = {-1.f, -1.f};
        d.SeatWeightsFor(c.t, base, seat);
        auto frameAt = [&](float turn, float roll, float lift, Quat& ring, float& sign, Quat& foot) {
            BoardFeet f = base;
            f.turn[s] = turn; f.roll[s] = roll; f.lift[s] = lift;
            std::vector<FTr> cs;
            d.ComponentPoseWithFeet(c.t, f, cs);
            foot = FootQ(cs, r.foot[s]);
            return FootRingFrame(cs.data(), game.data(), r, s, ring, sign);
        };
        Quat ring0, foot0;
        float sign0 = 0.f;
        CHECK(frameAt(0, 0, 0, ring0, sign0, foot0));
        float x[3], fx[3], y[3], z[3];
        AxisOf(ring0, 0, x); AxisOf(foot0, 0, fx);
        for (float& v : fx) v *= sign0;
        CHECK(Between(x, fx) < 0.5f);   // red's axis is the sole's normal
        // rigid with the foot, whatever the values (rolled near 90 deg too: no flip)
        const float vals[][3] = {{30, 0, 0}, {0, 30, 0}, {0, 0, 30}, {40, 20, 30}, {0, 85, 0}, {0, -85, 0}};
        float worstRigid = 0.f;
        for (const auto& v : vals) {
            Quat ring, foot;
            float sign = 0.f;
            CHECK(frameAt(v[0], v[1], v[2], ring, sign, foot));
            CHECK(sign == sign0);
            worstRigid = std::max(worstRigid, Apart(QMul(QInv(foot0), ring0), QMul(QInv(foot), ring)));
        }
        CHECK(worstRigid < 1.f);
        // what each value really turns about, against its ring (measured at zero)
        AxisOf(ring0, 1, y); AxisOf(ring0, 2, z);
        float turnAx[3], rollAx[3], liftAx[3];
        CHECK(RealAxis(d, r, c.t, s, base, 0, turnAx));
        CHECK(RealAxis(d, r, c.t, s, base, 1, rollAx));
        CHECK(RealAxis(d, r, c.t, s, base, 2, liftAx));
        const float wantTurn[3] = {sign0 * x[0], sign0 * x[1], sign0 * x[2]};
        const float wantLift[3] = {-y[0], -y[1], -y[2]};   // app_stage: lift += -(step about Y)
        const float eTurn = Between(turnAx, wantTurn), eRoll = Between(rollAx, z), eLift = Between(liftAx, wantLift);
        if (c.seated) { CHECK(eTurn < 45.f); CHECK(eLift < 45.f); }   // the right sense; the angle is only reported
        else { CHECK(eTurn < 1.f); CHECK(eLift < 1.f); }
        CHECK(eRoll < 90.f);   // the right sense; roll turns about the game's ankle -> toe line (not compensated)
        std::printf("ring frame %s: rigid %.2f deg; ring to real axis: red %.1f, blue %.1f, green %.1f deg\n", c.name, worstRigid, eTurn, eRoll, eLift);
    }
    std::printf("ring frame: %d clips checked, %d SKIPPED\n", ran, skipped);
}
