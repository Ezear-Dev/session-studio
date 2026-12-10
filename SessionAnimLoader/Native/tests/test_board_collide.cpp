// 2026-12-10 (owner: "move the feet freely around the board without them going through it, the sole still sets on the
// deck"): the board as a solid for the Studio's foot handles (board_mesh.h BoardPenetration, EditorDoc::BlockedByBoard).
#include "check.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/view_math.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace {
std::vector<FTr> RefPose() {
    const auto par = RefParents();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    std::vector<Quat> lq(n, QIdent);
    std::unique_ptr<bool[]> dd(new bool[n]);
    for (int i = 0; i < n; i++) dd[i] = true;
    std::vector<FTr> cs(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    ToComponent(cs.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    return cs;
}
bool ReadFile(const std::string& p, std::string& o) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return false;
    char b[65536]; size_t k;
    while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k);
    std::fclose(f);
    return true;
}
}   // namespace

TEST(board_solid_holds_the_shoe_out) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    CHECK(rig.Ok());
    const std::vector<FTr> cs = RefPose();
    const FTr &F = cs[rig.foot[0]], &T = cs[rig.toe[0]], &K = cs[rig.calf[0]];
    // the board laid along the shoe: its up = the sole's normal, its X = heel -> ball (as BoardPenetration measures)
    float up[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(F), up[0], up[1], up[2]);
    if (up[0] * (K.px - F.px) + up[1] * (K.py - F.py) + up[2] * (K.pz - F.pz) < 0.f) for (float& x : up) x = -x;
    const float hh = (F.px - T.px) * up[0] + (F.py - T.py) * up[1] + (F.pz - T.pz) * up[2];
    float fw[3] = {T.px - (F.px - up[0] * hh), T.py - (F.py - up[1] * hh), T.pz - (F.pz - up[2] * hh)};
    const float lf = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    for (float& x : fw) x /= lf;
    const float lat[3] = {up[1] * fw[2] - up[2] * fw[1], up[2] * fw[0] - up[0] * fw[2], up[0] * fw[1] - up[1] * fw[0]};
    float m[16] = {fw[0], fw[1], fw[2], 0, lat[0], lat[1], lat[2], 0, up[0], up[1], up[2], 0, 0, 0, 0, 1};
    Quat q;
    CHECK(MatrixRotation(m, q));
    // the board's seat surface "over" cm under the left toe bone, its middle dx along the shoe and dy across from the ball
    auto boardUnder = [&](float over, float dx, float dy) {
        BoardPose b;
        b.q = QNorm(q);
        for (int k = 0; k < 3; k++) b.p[k] = (&T.px)[k] + fw[k] * dx + lat[k] * dy - up[k] * (over + kDeckTopOverFlipper);
        return b;
    };
    const float on = BoardPenetration(cs.data(), rig, 0, boardUnder(0.05f, 0.f, 0.f));
    const float in1 = BoardPenetration(cs.data(), rig, 0, boardUnder(-0.8f, 0.f, 0.f));
    const float side = BoardPenetration(cs.data(), rig, 0, boardUnder(-0.8f, 0.f, 30.f));   // the board 30 cm aside
    const float far = BoardPenetration(cs.data(), rig, 0, boardUnder(5.f, 0.f, 0.f));
    const float atTruck = BoardPenetration(cs.data(), rig, 0, boardUnder(-6.f, 22.f, 0.f));   // the shoe at a truck under the deck
    std::printf("board solid: seated %.2f, 0.8 cm in %.2f, aside %.2f, 5 cm over %.2f, at a truck %.2f cm deep\n", on, in1, side, far, atTruck);
    CHECK(on == 0.f);
    CHECK_NEAR(in1, 0.8, 0.05);
    CHECK(side == 0.f && far == 0.f);
    CHECK(atTruck > 0.5f);
}

// the owner's KickFlip_6 (KickFlip_7, measured first, was never saved): in the air the right foot can be lowered onto the board and no further; out of it it moves
// freely; a paste or a conversion is not blocked (skipped without the owner's files)
TEST(board_solid_stops_the_foot_handle) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    const char* name = "KickFlip_RGS_regular_6.sanim";
    std::string skel, text, fig, err;
    if (!ReadFile(dir + "_skeleton.json", skel) || !ReadFile(dir + name, text)) return;
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return;
    const FigureVariant v = VariantOfClip(d.clip());
    if (!ReadFile(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, name, err)) return;
    const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size());
    int stopped = 0, seen = 0;
    for (float t : {0.23f, 0.31f, 0.46f, 0.54f}) {
        BoardPose b;
        if (!d.BoardAt(t, b)) continue;
        std::vector<FTr> cs;
        d.ComponentPose(t, cs, false);
        const FTr& F = cs[rig.foot[1]];
        float up[3] = {0.f, 0.f, 1.f};
        QRotVec(b.q, up[0], up[1], up[2]);
        // pull the right foot 60 cm toward the board's middle (through it if nothing held it)
        float toB[3] = {b.p[0] - F.px, b.p[1] - F.py, b.p[2] - F.pz};
        const float l = std::sqrt(toB[0] * toB[0] + toB[1] * toB[1] + toB[2] * toB[2]);
        const float target[3] = {F.px + toB[0] / l * 60.f, F.py + toB[1] / l * 60.f, F.pz + toB[2] / l * 60.f};
        const BoardFeet before = d.FeetAt(t);
        d.BoardFootTo(1, target, t);
        const bool blocked = d.TakeBoardBlock();
        // the whole way from before to after, in 200 steps: never through the board
        float worstOnWay = 0.f;
        {
            const BoardFeet after = d.FeetAt(t);
            for (int i = 1; i <= 200; i++) {
                const float u = i / 200.f;
                BoardFeet x = after;
                x.slide[1][0] = before.slide[1][0] + (after.slide[1][0] - before.slide[1][0]) * u;
                x.slide[1][1] = before.slide[1][1] + (after.slide[1][1] - before.slide[1][1]) * u;
                x.rise[1] = before.rise[1] + (after.rise[1] - before.rise[1]) * u;
                x.knee[1] = before.knee[1] + (after.knee[1] - before.knee[1]) * u;
                std::vector<FTr> way;
                d.ComponentPoseWithFeet(t, x, way);
                worstOnWay = std::fmax(worstOnWay, BoardPenetration(way.data(), rig, 1, b));
            }
        }
        std::vector<FTr> after;
        d.ComponentPose(t, after, false);
        const float deep = BoardPenetration(after.data(), rig, 1, b);
        const float moved = std::sqrt((after[rig.foot[1]].px - F.px) * (after[rig.foot[1]].px - F.px) + (after[rig.foot[1]].py - F.py) * (after[rig.foot[1]].py - F.py) + (after[rig.foot[1]].pz - F.pz) * (after[rig.foot[1]].pz - F.pz));
        std::printf("KickFlip_6 t %.2f: right foot pulled at the board: moved %.1f cm, %s, %.2f cm in it, at most %.2f on the way (board up z %.2f)\n",
                    t, moved, blocked ? "stopped" : "not stopped", deep, worstOnWay, up[2]);
        CHECK(deep <= 0.36f);        // never into the board past the tolerance
        CHECK(worstOnWay <= 0.5f);   // nor through it on the way
        seen++;
        if (blocked) stopped++;
    }
    CHECK(seen > 0);
    CHECK(stopped > 0);
    // off: the same pull goes into the board
    d.footCollide = false;
    BoardPose b;
    if (d.BoardAt(0.23f, b)) {
        std::vector<FTr> cs;
        d.ComponentPose(0.23f, cs, false);
        const FTr& F = cs[rig.foot[1]];
        const float target[3] = {b.p[0], b.p[1], b.p[2] + 3.f};
        d.BoardFootTo(1, target, 0.23f);
        std::vector<FTr> after;
        d.ComponentPose(0.23f, after, false);
        std::printf("KickFlip_6 t 0.23, collide off: %.2f cm in the board\n", BoardPenetration(after.data(), rig, 1, b));
        (void)F;
    }
}
