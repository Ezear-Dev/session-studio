// 2026-12-10 (owner: "the collider does not follow the board"): 12-step drags of the right foot of the owner's KickFlip_7
// in 26 directions, measured against the real board (board.glb's triangles placed as the Studio draws them): never in
// it, and stopped near it (skipped without the owner's files). Found: 0.05 cm allowed at each step crept 0.8 cm in.
#include "check.h"
#include "../src/pelvis.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
TEST(board_solid_follows_the_real_board) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; };
    std::string skel, text, fig, err, glb;
    const char* name = "KickFlip_RGS_regular_7.sanim";
    if (!read(dir + "_skeleton.json", skel) || !read(dir + name, text)) return;
    {
        std::string here = __FILE__;
        for (char& ch : here) if (ch == 92) ch = 47;
        const size_t at = here.find("SessionAnimLoader/Native/tests/");
        if (at == std::string::npos || !read(here.substr(0, at) + "SessionStudio/dist/board.glb", glb)) return;
    }
    BoardModel bm;
    if (!LoadBoardModel(glb, bm, err)) return;
    EditorDoc d0;
    if (!d0.LoadSkeleton(skel, err) || !d0.OpenClip(text, name, err)) return;
    const FigureVariant v = VariantOfClip(d0.clip());
    if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig)) return;
    int falseStops = 0, inside = 0, stops = 0, tries = 0;
    for (float t : {0.30f, 0.45f}) {
        for (int dirI = 0; dirI < 26; dirI++) {
            EditorDoc d;
            d.LoadSkeleton(skel, err); d.OpenClip(text, name, err); d.LoadFigure(fig, v, err); d.OpenClip(text, name, err);
            const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size());
            BoardPose b;
            if (!d.BoardAt(t, b)) continue;
            const int ix = dirI % 3 - 1, iy = dirI / 3 % 3 - 1, iz = dirI / 9 - 1;
            if (!ix && !iy && !iz) continue;
            std::vector<FTr> cs;
            d.ComponentPose(t, cs, false);
            const FTr& F = cs[rig.foot[1]];
            const float l = std::sqrt((float)(ix * ix + iy * iy + iz * iz));
            for (int step = 1; step <= 12; step++) {   // a drag in 3 cm steps, as the mouse would
                std::vector<FTr> now;
                d.ComponentPose(t, now, false);
                const FTr& N = now[rig.foot[1]];
                const float tg[3] = {N.px + ix / l * 3.f, N.py + iy / l * 3.f, N.pz + iz / l * 3.f};
                d.BoardFootTo(1, tg, t);
            }
            tries++;
            const bool stopped = d.TakeBoardBlock();
            std::vector<FTr> after;
            d.ComponentPose(t, after, false);
            // nearest real board vertex to the shoe points / shin balls (the drawn board: Flipper bone at b)
            Mesh placed;
            PlaceBoardModel(bm, b, 0, placed);
            float P[kBoardSolidPoints][3], R[kBoardSolidPoints];
            const int np = BoardSolidPoints(after.data(), rig, 1, P, R);
            // the real board's surface: nearest point of its triangles to each test point, minus the point's radius
            auto segTri = [](const float* p, const float* a, const float* b, const float* c) {
                float ab[3], ac[3], ap[3];
                for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
                auto dot = [](const float* x, const float* y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
                const float d1 = dot(ab, ap), d2 = dot(ac, ap);
                float q[3];
                auto at = [&](float v, float w) { for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w; };
                if (d1 <= 0 && d2 <= 0) at(0, 0);
                else {
                    float bp[3]; for (int k = 0; k < 3; k++) bp[k] = p[k] - b[k];
                    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
                    float cp[3]; for (int k = 0; k < 3; k++) cp[k] = p[k] - c[k];
                    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
                    const float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
                    if (d3 >= 0 && d4 <= d3) at(1, 0);
                    else if (d6 >= 0 && d5 <= d6) at(0, 1);
                    else if (vc <= 0 && d1 >= 0 && d3 <= 0) at(d1 / (d1 - d3), 0);
                    else if (vb <= 0 && d2 >= 0 && d6 <= 0) at(0, d2 / (d2 - d6));
                    else if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int k = 0; k < 3; k++) q[k] = b[k] + (c[k] - b[k]) * w; }
                    else { const float den = 1.f / (va + vb + vc); at(vb * den, vc * den); }
                }
                return std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
            };
            float shoe = 1e9f, shin = 1e9f;
            for (size_t ti = 0; ti + 2 < placed.idx.size(); ti += 3) {
                const float *va = placed.verts[placed.idx[ti]].pos, *vb = placed.verts[placed.idx[ti + 1]].pos, *vc = placed.verts[placed.idx[ti + 2]].pos;
                for (int i = 0; i < np; i++) {
                    const float dd = segTri(P[i], va, vb, vc) - R[i];
                    if (R[i] > 0.f) shin = std::fmin(shin, dd); else shoe = std::fmin(shoe, dd);
                }
            }
            const float pen = BoardPenetration(after.data(), rig, 1, b);
            if (stopped) {
                stops++;
                const float near = std::fmin(shoe, shin);
                if (near > 3.5f) falseStops++;
            }
            if (pen > 0.31f) inside++;
            (void)F;
        }
    }
    CHECK(inside == 0);
    CHECK(falseStops == 0);
    CHECK(stops > 0);
    std::printf("board solid vs the real board: %d drags, %d stopped, %d stopped >3 cm from the real board, %d ended inside\n", tries, stops, falseStops, inside);
}
