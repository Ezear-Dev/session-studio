// 2026-12-10 (owner: "I pull on Y, the foot stops, then goes on sliding another way if I keep pulling"): an arrow drag as
// ImGuizmo makes it (each frame: the foot as shown, moved along one world axis to the mouse) on a free foot of the
// owner's KickFlip_6 in the air. Measured before: up to 85 cm off the arrow's line (a value at its limit left the pull
// to the others; a 0.3-0.5 cm miss a frame added up; past the leg's reach the mod's shortening led the foot along it;
// the vertical arrow raised it along the flipped deck's up). Now it stays near the line and stops (skipped without the
// owner's files)
#include "check.h"
#include "../src/pelvis.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
TEST(foot_arrow_stays_on_its_line) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; };
    std::string skel, text, fig, err;
    const char* name = "KickFlip_RGS_regular_6.sanim";
    if (!read(dir + "_skeleton.json", skel) || !read(dir + name, text)) return;
    EditorDoc d0;
    if (!d0.LoadSkeleton(skel, err) || !d0.OpenClip(text, name, err)) return;
    const FigureVariant v = VariantOfClip(d0.clip());
    if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig)) return;
    float worst = 0.f;
    int drags = 0, limits = 0;
    for (int side = 0; side < 2; side++)
    for (float t : {0.30f, 0.45f}) {
        for (int ax = 0; ax < 3; ax++) for (int sg = -1; sg <= 1; sg += 2) {
            EditorDoc d;
            d.LoadSkeleton(skel, err); d.OpenClip(text, name, err); d.LoadFigure(fig, v, err); d.OpenClip(text, name, err);
            if (!d.BoardFootFree(side, t)) continue;
            const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size());
            std::vector<FTr> cs;
            d.ComponentPose(t, cs, false);
            const float S[3] = {cs[rig.foot[side]].px, cs[rig.foot[side]].py, cs[rig.foot[side]].pz};
            float off = 0.f;
            for (int step = 1; step <= 80; step++) {   // 60 cm of pull in 0.75 cm frames
                std::vector<FTr> now;
                d.ComponentPose(t, now, false);
                float tg[3] = {now[rig.foot[side]].px, now[rig.foot[side]].py, now[rig.foot[side]].pz};
                tg[ax] = S[ax] + sg * 0.75f * step;
                if (ax == 2 && d.FeetRiseMode() && !d.BoardFootFree(side, t)) d.BoardFootRiseTo(side, tg, t);
                else d.BoardFootTo(side, tg, t);
                d.TakeBoardBlock();
                if (d.TakeFootLimit()) limits++;
                std::vector<FTr> after;
                d.ComponentPose(t, after, false);
                const float* B = &after[rig.foot[side]].px;
                float q = 0.f;
                for (int k = 0; k < 3; k++) if (k != ax) q += (B[k] - S[k]) * (B[k] - S[k]);
                off = std::fmax(off, std::sqrt(q));
            }
            drags++;
            worst = std::fmax(worst, off);
        }
    }
    if (!drags) return;
    CHECK(worst < 5.f);
    CHECK(limits > 0);
    std::printf("foot arrows on KickFlip_6 in the air: %d drags of 60 cm, at most %.1f cm off the arrow's line, %d frames at a limit\n", drags, worst, limits);
}
