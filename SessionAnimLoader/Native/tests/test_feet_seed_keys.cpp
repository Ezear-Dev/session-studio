// 2026-12-10 (owner: "when I move the foot between flip and landing, the legs at the flip and the landing no longer
// match the recorded pose"): the body's automatic keys sit at the start, the flip and the landing (SeedKeys, until 2026-12-11); a foot's
// first key only got one at the start, so a foot moved in the air also moved at the flip and the landing. A foot's first
// key now keys the same instants with what the foot had there (skipped without the owner's files)
#include "check.h"
#include "../src/pelvis.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
TEST(feet_first_key_holds_flip_and_landing) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; };
    std::string skel, text, fig, err;
    const char* name = "KickFlip_RGS_regular.sanim";
    if (!read(dir + "_skeleton.json", skel) || !read(dir + name, text)) { std::printf("SKIPPED seed keys: %s missing\n", name); return; }
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return;
    const FigureVariant v = VariantOfClip(d.clip());
    if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, name, err)) return;
    d.ResetFeet();   // the feet as the game has them: no foot key
    const std::vector<float> seeds = d.SeedTimes();
    CHECK(seeds.size() == 3);   // start, flip, last instant
    if (seeds.size() < 3) return;
    const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size());
    auto ankle = [&](float t, int s, float o[3]) { std::vector<FTr> cs; d.ComponentPose(t, cs, false); o[0] = cs[rig.foot[s]].px; o[1] = cs[rig.foot[s]].py; o[2] = cs[rig.foot[s]].pz; };
    BoardFeet before[3];
    float seen[2][3];
    for (int i = 0; i < 2; i++) ankle(seeds[i], 1, seen[i]);   // start, flip
    for (int i = 0; i < 3; i++) before[i] = d.FeetAt(seeds[i]);
    const float mid = 0.5f * (seeds[1] + seeds[2]);
    float a[3];
    ankle(mid, 1, a);
    const float target[3] = {a[0], a[1] + 8.f, a[2]};
    CHECK(d.BoardFootTo(1, target, mid));
    float moved[3];
    ankle(mid, 1, moved);
    const float went = std::sqrt((moved[0] - a[0]) * (moved[0] - a[0]) + (moved[1] - a[1]) * (moved[1] - a[1]) + (moved[2] - a[2]) * (moved[2] - a[2]));
    CHECK(went > 4.f);
    float worst = 0.f;   // the values (the ankle also moves by the seating of a placed foot)
    for (int i = 0; i < 3; i++) {
        const BoardFeet now = d.FeetAt(seeds[i]);
        worst = std::fmax(worst, std::fabs(now.slide[1][0] - before[i].slide[1][0]) + std::fabs(now.slide[1][1] - before[i].slide[1][1]) + std::fabs(now.rise[1] - before[i].rise[1]));
    }
    CHECK(worst < 0.05f);
    for (int i = 0; i < 2; i++) {   // the legs at the start and the flip do not move (not the last instant: a placed foot is
        float now[3];                // seated on the deck there)
        ankle(seeds[i], 1, now);
        CHECK(std::fabs(now[0] - seen[i][0]) + std::fabs(now[1] - seen[i][1]) + std::fabs(now[2] - seen[i][2]) < 0.05f);
    }
    CHECK(d.clip().feetA[1].size() == 4);   // start, flip, last instant and the moved one
    // 2026-12-10 (review): between the keys the foot never goes the other way (eased keys swung it 0.9 cm back), also in
    // the clip as saved (the game plays the file) and for a first move between the start and the flip
    auto overshoot = [&](const EditorDoc& doc, float at) {
        const BoardFeet k = doc.FeetAt(at);
        float out = 0.f;
        for (float x = 0.f; x <= doc.clip().duration; x += 0.002f) {
            const BoardFeet f = doc.FeetAt(x);
            const float v[3] = {f.slide[1][0], f.slide[1][1], f.rise[1]}, key[3] = {k.slide[1][0], k.slide[1][1], k.rise[1]};
            for (int i = 0; i < 3; i++) out = std::fmax(out, std::fmax(std::min(0.f, key[i]) - v[i], v[i] - std::max(0.f, key[i])));
        }
        return out;
    };
    CHECK(overshoot(d, mid) < 0.05f);
    EditorDoc back;
    CHECK(back.LoadSkeleton(skel, err) && back.OpenClip(ClipToJson(d.clip()), name, err));
    CHECK(overshoot(back, mid) < 0.05f);
    d.ResetFeet();
    const float early = 0.5f * (seeds[0] + seeds[1]);
    ankle(early, 1, a);
    const float target2[3] = {a[0], a[1] + 8.f, a[2]};
    CHECK(d.BoardFootTo(1, target2, early));
    CHECK(overshoot(d, early) < 0.05f);
    std::printf("foot moved %.1f cm at %.2f s: at the start / flip %.2f / end %.2f its values moved at most %.3f (%d keys)\n",
                went, mid, seeds[1], seeds[2], worst, (int)d.clip().feetA[1].size());
}
