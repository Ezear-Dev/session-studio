// 2026-12-11 (owner: no raised foot as a fix): the heel / toes ring changes the heel angle and nothing else, on the owner's
// clips. A missing clip is reported as SKIPPED.
#include "check.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cstdio>
#include <string>

namespace {
const std::string kHeelDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadHeel(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool OpenHeel(EditorDoc& d, const char* name) {
    std::string skel, text, fig, err;
    if (!ReadHeel(kHeelDir + "_skeleton.json", skel) || !ReadHeel(kHeelDir + name, text)) return false;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return ReadHeel(kHeelDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, name, err);
}
}

TEST(heel_ring_changes_the_heel_angle_only) {
    for (const char* name : {"KickFlip_RGS_regular_7.sanim", "Manual_RGS_regular.sanim"}) {
        EditorDoc d;
        if (!OpenHeel(d, name)) { std::printf("SKIPPED heel only: %s missing\n", name); continue; }
        const float t = d.KeyTime(d.clip().duration);
        for (int s = 0; s < 2; s++) for (float deg : {-20.f, 20.f, 40.f}) {
            EditorDoc e = d;
            const BoardFeet was = e.FeetAt(t);
            e.BoardFootLiftBy(s, deg, t);
            const BoardFeet now = e.FeetAt(t);
            CHECK_NEAR(now.rise[s], was.rise[s], 0.01f);
            CHECK_NEAR(now.turn[s], was.turn[s], 0.01f);
            CHECK_NEAR(now.roll[s], was.roll[s], 0.01f);
            CHECK_NEAR(now.slide[s][0], was.slide[s][0], 0.01f);
            CHECK_NEAR(now.slide[s][1], was.slide[s][1], 0.01f);
        }
    }
}
