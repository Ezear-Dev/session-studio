// 2026-12-10 (code review of the foot handles, owner's KickFlip_6; skipped without the owner's files):
// - the knee slider and the rings moved the shin or toes through the board (the sub-steps were counted from the ankle);
// - the vertical arrow of a foot rolled 80-90 deg moved it as far aside as up;
// - at a limit a foot stops in the direction that would pass it, and the other direction still moves it
#include "check.h"
#include "../src/pelvis.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace {   // helpers of these tests
const std::string kDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool Read(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool Open(EditorDoc& d, const char* name) {
    std::string skel, text, fig, err;
    if (!Read(kDir + "_skeleton.json", skel) || !Read(kDir + name, text)) return false;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return Read(kDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, name, err);
}
PelvisRig Rig(const EditorDoc& d) { return BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size()); }
void Ankle(const EditorDoc& d, float t, int s, float o[3]) { const PelvisRig r = Rig(d); std::vector<FTr> cs; d.ComponentPose(t, cs, false); o[0] = cs[r.foot[s]].px; o[1] = cs[r.foot[s]].py; o[2] = cs[r.foot[s]].pz; }
float Pull(EditorDoc& d, int s, float t, int ax, float step, int n, int* limits) {   // returns how far the ankle went
    float S[3], E[3]; Ankle(d, t, s, S);
    for (int k = 1; k <= n; k++) {
        float tg[3]; Ankle(d, t, s, tg); tg[ax] = S[ax] + step * k;
        d.BoardFootTo(s, tg, t);
        if (d.TakeFootLimit() && limits) (*limits)++;
        d.TakeBoardBlock();
    }
    Ankle(d, t, s, E);
    return std::sqrt((E[0]-S[0])*(E[0]-S[0]) + (E[1]-S[1])*(E[1]-S[1]) + (E[2]-S[2])*(E[2]-S[2]));
}
}
TEST(foot_jumps_never_cross_the_board) {
    const char* name = "KickFlip_RGS_regular_6.sanim";
    { EditorDoc d; if (!Open(d, name)) return; }
        int bad = 0, jumps = 0; float worstBy = 0.f;
    for (int s = 0; s < 2; s++) for (float t : {0.30f, 0.45f}) for (int dirI = 0; dirI < 27; dirI++) {
        const int ix = dirI % 3 - 1, iy = dirI / 3 % 3 - 1, iz = dirI / 9 - 1;
        EditorDoc d0; Open(d0, name);
        const PelvisRig rig = Rig(d0);
        BoardPose b; if (!d0.BoardAt(t, b)) continue;
        float S[3]; Ankle(d0, t, s, S);
        for (int k = 1; k <= 12; k++) { float tg[3]; Ankle(d0, t, s, tg); tg[0] += ix * 2.f; tg[1] += iy * 2.f; tg[2] += iz * 2.f; d0.BoardFootTo(s, tg, t); }
        for (int kind = 0; kind < 4; kind++) for (int sg = -1; sg <= 1; sg += 2) {
            EditorDoc d = d0;
            const BoardFeet before = d.FeetAt(t);
            if (kind == 0) d.BoardKneeSet(s, sg * 60.f, t);
            if (kind == 1) d.BoardFootTurnBy(s, sg * 90.f, t);
            if (kind == 2) d.BoardFootRollBy(s, sg * 90.f, t);
            if (kind == 3) d.BoardFootLiftBy(s, sg * 60.f, t);
            const BoardFeet after = d.FeetAt(t);
            auto depth = [&](const BoardFeet& x) { std::vector<FTr> cs; d0.ComponentPoseWithFeet(t, x, cs); return BoardPenetration(cs.data(), rig, s, b); };
            const float allow = std::max(0.3f, depth(before));
            jumps++;
            float over = 0.f;
            for (int i = 1; i <= 60; i++) {
                const float u = i / 60.f; BoardFeet x = after;
                x.knee[s] = before.knee[s] + (after.knee[s] - before.knee[s]) * u;
                x.turn[s] = before.turn[s] + (after.turn[s] - before.turn[s]) * u;
                x.roll[s] = before.roll[s] + (after.roll[s] - before.roll[s]) * u;
                x.lift[s] = before.lift[s] + (after.lift[s] - before.lift[s]) * u;
                over = std::max(over, depth(x) - allow);
            }
            if (over > 0.5f) { bad++; worstBy = std::max(worstBy, over); }
        }
    }
    CHECK(jumps > 0);
    CHECK(bad == 0);
    std::printf("knee / ring jumps beside the board: %d, %d crossed it on the way (worst %.1f cm over)\n", jumps, bad, worstBy);
}
TEST(foot_rolled_on_its_edge_goes_straight_up) {
    const char* name = "KickFlip_RGS_regular_6.sanim";
    { EditorDoc d; if (!Open(d, name)) return; }
    float worstAside = 0.f, leastUp = 1e9f;
    int n = 0;
    for (int s = 0; s < 2; s++) for (float t : {0.30f, 0.45f}) for (float roll : {-90.f, -80.f, 80.f, 90.f}) {
        EditorDoc d; Open(d, name);
        if (!d.BoardFootFree(s, t)) continue;
        d.BoardFootRollBy(s, roll, t);
        float S[3], E[3];
        Ankle(d, t, s, S);
        Pull(d, s, t, 2, 0.75f, 8, nullptr);
        Ankle(d, t, s, E);
        n++;
        leastUp = std::min(leastUp, E[2] - S[2]);
        worstAside = std::max(worstAside, std::hypot(E[0] - S[0], E[1] - S[1]));
    }
    if (!n) return;
    CHECK(leastUp > 4.f);
    CHECK(worstAside < 2.f);
    std::printf("vertical arrow on %d rolled feet, 6 cm: at least %.2f up, at most %.2f aside\n", n, leastUp, worstAside);
}
TEST(foot_at_a_limit_still_moves_the_other_way) {
    const char* name = "KickFlip_RGS_regular_6.sanim";
    { EditorDoc d; if (!Open(d, name)) return; }
    int limited = 0, blocked = 0;
    for (int s = 0; s < 2; s++) for (float t : {0.30f, 0.45f}) for (int ax = 0; ax < 3; ax++) for (int sg = -1; sg <= 1; sg += 2) {
        EditorDoc d; Open(d, name);
        if (!d.BoardFootFree(s, t)) continue;
        int lim = 0;
        Pull(d, s, t, ax, sg * 0.75f, 120, &lim);
        if (!lim) continue;
        limited++;
        for (int bx = 0; bx < 3; bx++) {
            EditorDoc e = d, f = d;
            const float p = Pull(e, s, t, bx, 0.75f, 20, nullptr), m = Pull(f, s, t, bx, -0.75f, 20, nullptr);
            if (p < 1.f && m < 1.f) blocked++;
        }
    }
    if (!limited) return;
    CHECK(blocked == 0);
    std::printf("feet at a limit: %d cases, %d arrows blocked both ways\n", limited, blocked);
}
