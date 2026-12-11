// 2026-12-10 (owner: put a foot on the board, slide it on it, take it off; measured on the EDITED pose, per foot, never by
// the clip's kind). Studio only: the deck's top is the surface the mod seats feet on (board.h).
// The clip tests read the owner's clips and are skipped without them.
#include "check.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/view_math.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace {   // helpers of these tests
const std::string kTopDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadTop(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool OpenTop(EditorDoc& d, const char* name) {
    std::string skel, text, fig, err;
    if (!ReadTop(kTopDir + "_skeleton.json", skel) || !ReadTop(kTopDir + name, text)) return false;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return ReadTop(kTopDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, name, err);
}
PelvisRig RigOf(const EditorDoc& d) { return BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), (int)d.skeleton().names.size()); }
SoleTop TopOf(const EditorDoc& d, float t, int s) {
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    BoardPose b;
    if (!d.BoardAt(t, b)) return SoleTop{};
    return SoleOverDeckTop(cs.data(), RigOf(d), s, b);
}
void AnkleOf(const EditorDoc& d, float t, int s, float o[3]) { const PelvisRig r = RigOf(d); std::vector<FTr> cs; d.ComponentPose(t, cs, false); o[0] = cs[r.foot[s]].px; o[1] = cs[r.foot[s]].py; o[2] = cs[r.foot[s]].pz; }
float Depth(const EditorDoc& d, float t, int s) {
    std::vector<FTr> cs; d.ComponentPose(t, cs, false);
    BoardPose b; if (!d.BoardAt(t, b)) return 0.f;
    return BoardPenetration(cs.data(), RigOf(d), s, b);
}
// a moment of a flip trick where foot s is free and over an upright deck, its sole facing it
struct Spot { float t; int s; };
std::vector<Spot> FreeOverDeck(const char* name) {
    std::vector<Spot> out;
    EditorDoc d;
    if (!OpenTop(d, name)) return out;
    for (float t = 0.05f; t < d.clip().duration; t += 3.f / 60.f) for (int s = 0; s < 2; s++) {
        BoardPose b;
        if (!d.BoardAt(t, b) || !d.BoardFootFree(s, t)) continue;
        float up[3] = {0.f, 0.f, 1.f};
        QRotVec(b.q, up[0], up[1], up[2]);
        if (up[2] < 0.8f) continue;
        const SoleTop st = TopOf(d, t, s);
        if (st.facing && st.inside >= 4 && st.gap > 1.5f && st.gap < 20.f) out.push_back({t, s});
    }
    return out;
}
bool FindFreeOverDeck(const char* name, float& tOut, int& sOut) {
    const auto v = FreeOverDeck(name);
    if (v.empty()) return false;
    tOut = v[0].t; sOut = v[0].s;
    return true;
}
}

// the deck's top under the reference foot: found, and not when the deck is upside down or beside the foot
TEST(sole_over_deck_top_measures_the_top_only) {
    const auto par = RefParents();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    std::vector<Quat> lq(n, QIdent);
    std::unique_ptr<bool[]> dd(new bool[n]);
    for (int i = 0; i < n; i++) dd[i] = true;
    std::vector<FTr> cs(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    ToComponent(cs.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    const FTr &F = cs[rig.foot[0]], &T = cs[rig.toe[0]], &K = cs[rig.calf[0]];
    float up[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(F), up[0], up[1], up[2]);
    if (up[0] * (K.px - F.px) + up[1] * (K.py - F.py) + up[2] * (K.pz - F.pz) < 0.f) for (float& x : up) x = -x;
    const float hh = (F.px - T.px) * up[0] + (F.py - T.py) * up[1] + (F.pz - T.pz) * up[2];
    float fw[3] = {T.px - (F.px - up[0] * hh), T.py - (F.py - up[1] * hh), T.pz - (F.pz - up[2] * hh)};
    const float lf = std::sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    for (float& x : fw) x /= lf;
    const float lat[3] = {up[1] * fw[2] - up[2] * fw[1], up[2] * fw[0] - up[0] * fw[2], up[0] * fw[1] - up[1] * fw[0]};
    // the deck along the shoe, its middle under the ball, its top + kSoleOverDeck at the toe bone's level
    float m[16] = {fw[0], fw[1], fw[2], 0, lat[0], lat[1], lat[2], 0, up[0], up[1], up[2], 0, 0, 0, 0, 1};
    Quat q;
    CHECK(MatrixRotation(m, q));
    BoardPose b;
    b.q = QNorm(q);
    for (int k = 0; k < 3; k++) b.p[k] = (&T.px)[k] - up[k] * (kDeckTopOverFlipper + kSoleOverDeck);
    const SoleTop on = SoleOverDeckTop(cs.data(), rig, 0, b);
    CHECK(on.facing);
    CHECK(on.inside == 7);
    CHECK(std::fabs(on.gap) < 0.05f);
    CHECK(SoleOnDeckTop(on));
    CHECK(BoardPenetration(cs.data(), rig, 0, b) < 0.01f);
    BoardPose low = b;   // 3 cm under the sole: over the top, not on it
    for (int k = 0; k < 3; k++) low.p[k] -= up[k] * 3.f;
    const SoleTop over = SoleOverDeckTop(cs.data(), rig, 0, low);
    CHECK(std::fabs(over.gap - 3.f) < 0.05f && !SoleOnDeckTop(over));
    BoardPose flip = b;   // upside down: its top faces away from the sole
    flip.q = QNorm(QMul(b.q, Quat{1.f, 0.f, 0.f, 0.f}));
    CHECK(!SoleOverDeckTop(cs.data(), rig, 0, flip).facing);
    BoardPose aside = b;   // 40 cm to the side: no sole point over it
    for (int k = 0; k < 3; k++) aside.p[k] += lat[k] * 40.f;
    CHECK(SoleOverDeckTop(cs.data(), rig, 0, aside).inside == 0);
    CHECK(!SoleOnDeckTop(SoleOverDeckTop(cs.data(), rig, 0, aside)));
    std::printf("deck top under the reference sole: gap %.3f cm, %d points over it; 3 cm lower: gap %.2f\n", on.gap, on.inside, over.gap);
}

// a free foot of a flip trick over its deck: put on the top, slid along it on the top, taken off by the vertical arrow
TEST(foot_put_on_the_deck_slides_on_its_top_and_comes_off) {
    int done = 0, spotsAll = 0, floorAll = 0;
    for (const char* name : {"KickFlip_RGS_regular_6.sanim", "KickFlip_RGS_regular_8.sanim", "Treflip_RGS_regular_9.sanim"}) {
        const std::vector<Spot> spots = FreeOverDeck(name);
        if (spots.empty()) { std::printf("SKIPPED put on the deck: %s missing, or no free foot over an upright deck\n", name); continue; }
        // every spot: the put brings the sole onto the top, or as low as the mod lets it (said, and lower than before)
        EditorDoc d;
        float t = -1.f; int s = 0, onTop = 0, floor = 0; float worstFloor = 0.f;
        for (const Spot& sp : spots) {
            EditorDoc e;
            OpenTop(e, name);
            const float gap0 = TopOf(e, sp.t, sp.s).gap;
            const char* why = nullptr;
            const bool putOk = e.BoardFootSetDown(sp.s, sp.t, &why);
            if (!putOk) {   // 2026-12-10: refused rather than left higher over the deck: nothing may have changed
                CHECK(why && std::string(why).rfind("nothing changed", 0) == 0);
                CHECK(std::fabs(TopOf(e, sp.t, sp.s).gap - gap0) < 0.001f);
                floor++;
                continue;
            }
            const SoleTop put = TopOf(e, sp.t, sp.s);
            CHECK(Depth(e, sp.t, sp.s) < 0.3f);
            if (!why) {
                onTop++;
                CHECK(e.BoardFootContact(sp.s, sp.t) == EditorDoc::FootContact::OnTop);
                CHECK(put.gap >= -0.05f && put.gap < kSoleTopTouch);
                if (t < 0.f) { d = e; t = sp.t; s = sp.s; }
            } else {
                floor++;
                CHECK(std::string(why).rfind("lowered as far", 0) == 0);
                CHECK(put.gap < gap0 - 0.05f);
                worstFloor = std::max(worstFloor, put.gap);
            }
        }
        spotsAll += (int)spots.size();
        floorAll += floor;
        std::printf("%s: %d free feet over the deck: %d put on its top, %d stopped higher by the mod's floor (at most %.1f cm over it)\n",
                    name, (int)spots.size(), onTop, floor, worstFloor);
        if (t < 0.f) continue;
        EditorDoc fresh;
        OpenTop(fresh, name);
        const std::string before = ClipToJson(fresh.clip());
        const SoleTop put = TopOf(d, t, s);
        // slid with the flat arrows (world X, both ways), the gesture begun on the top
        float worstGap = 0.f, went = 0.f; int held = 0, left = 0;
        for (int sg = -1; sg <= 1; sg += 2) {
            EditorDoc e = d;
            e.BoardTopHoldBegin(s, t);
            CHECK(e.BoardTopHeld(s));
            float S[3], E[3];
            AnkleOf(e, t, s, S);
            for (int k = 1; k <= 15; k++) {
                float tg[3];
                AnkleOf(e, t, s, tg);
                tg[0] = S[0] + sg * 1.f * k;
                e.BoardFootTo(s, tg, t);
                e.TakeBoardBlock(); e.TakeFootLimit();
                if (e.TakeTopLeft()) { left++; break; }
                const SoleTop st = TopOf(e, t, s);
                worstGap = std::max(worstGap, std::fabs(st.gap));
                CHECK(Depth(e, t, s) < 0.3f);
                held++;
            }
            AnkleOf(e, t, s, E);
            went = std::max(went, std::fabs(E[0] - S[0]));
            e.BoardKneeLockEnd();
            CHECK(!e.BoardTopHeld(s));
        }
        CHECK(held > 0);
        CHECK(worstGap < kSoleTopTouch);
        CHECK(went > 5.f);
        // taken off: the vertical arrow, no hold
        {
            EditorDoc e = d;
            e.BoardTopHoldBegin(s, t);
            e.BoardTopHoldEnd(s);
            float S[3];
            AnkleOf(e, t, s, S);
            for (int k = 1; k <= 8; k++) { float tg[3]; AnkleOf(e, t, s, tg); tg[2] = S[2] + 0.75f * k; e.BoardFootTo(s, tg, t); }
            const SoleTop st = TopOf(e, t, s);
            CHECK(st.gap > 3.f);
            CHECK(e.BoardFootContact(s, t) == EditorDoc::FootContact::Free);
        }
        // measuring the contact changes nothing in the clip
        fresh.BoardFootContact(s, t);
        fresh.BoardTopHoldBegin(s, t);
        fresh.BoardKneeLockEnd();
        CHECK(ClipToJson(fresh.clip()) == before);
        std::printf("%s side %d at %.2f s: put on the top (gap %.2f cm), slid %d steps (worst gap %.2f cm, %.1f cm along X, left the top %d times)\n",
                    name, s, t, put.gap, held, worstGap, went, left);
        done++;
    }
    if (spotsAll) CHECK(done > 0);
    std::printf("put on the deck's top: %d clips tried, %d of %d spots stopped by the mod's floor\n", done, floorAll, spotsAll);
}

// a gesture that does not start on the deck's top is not held (older behaviour kept)
TEST(foot_not_on_the_top_is_not_held) {
    float t; int s;
    if (!FindFreeOverDeck("KickFlip_RGS_regular_8.sanim", t, s)) { std::printf("SKIPPED foot not on the top: KickFlip_RGS_regular_8.sanim missing or no free foot over its deck\n"); return; }
    EditorDoc d;
    OpenTop(d, "KickFlip_RGS_regular_8.sanim");
    d.BoardTopHoldBegin(s, t);
    CHECK(!d.BoardTopHeld(s));
    EditorDoc e;   // the same drag without any hold call gives the same values
    OpenTop(e, "KickFlip_RGS_regular_8.sanim");
    float a[3];
    AnkleOf(d, t, s, a);
    const float tg[3] = {a[0] + 4.f, a[1], a[2]};
    d.BoardFootTo(s, tg, t);
    e.BoardFootTo(s, tg, t);
    CHECK(ClipToJson(d.clip()) == ClipToJson(e.clip()));
}

// the owner's wedged foot (KickFlip_8, left foot, frame 38): where it is against the board (a measure, no rule)
TEST(wedged_foot_of_kickflip_8_measured) {
    EditorDoc d;
    if (!OpenTop(d, "KickFlip_RGS_regular_8.sanim")) { std::printf("SKIPPED wedged foot: KickFlip_RGS_regular_8.sanim missing\n"); return; }
    for (float fps : {30.f, 60.f}) {
        const float t = 38.f / fps;
        if (t > d.clip().duration) continue;
        const SoleTop st = TopOf(d, t, 0);
        const int c = (int)d.BoardFootContact(0, t);
        std::printf("KickFlip_8 left foot, frame 38 at %.0f fps (%.3f s): contact %d (0 none 1 free 2 touching 3 top 4 seated), facing %d, %d sole points over the deck, gap %.2f cm, %.2f cm inside the solid\n",
                    fps, t, c, (int)st.facing, st.inside, st.gap, Depth(d, t, 0));
    }
    // on the deck's top there (measured above): the flat arrows slide it both ways along X and Y, the vertical one lifts it
    const float t = 38.f / 60.f;
    if (d.BoardFootContact(0, t) != EditorDoc::FootContact::OnTop) return;
    for (int ax = 0; ax < 3; ax++) for (int sg = -1; sg <= 1; sg += 2) {
        if (ax == 2 && sg < 0) continue;   // down: into the deck, stopped by design
        EditorDoc e = d;
        e.BoardTopHoldBegin(0, t);
        if (ax == 2) e.BoardTopHoldEnd(0);
        float S[3], E[3];
        AnkleOf(e, t, 0, S);
        for (int k = 1; k <= 8; k++) { float tg[3]; AnkleOf(e, t, 0, tg); tg[ax] = S[ax] + sg * 0.75f * k; e.BoardFootTo(0, tg, t); e.TakeBoardBlock(); e.TakeFootLimit(); e.TakeTopLeft(); }
        AnkleOf(e, t, 0, E);
        const float moved = (E[ax] - S[ax]) * sg;
        std::printf("  KickFlip_8 frame 38, axis %d %+d: moved %.2f cm, %.2f cm inside the solid\n", ax, sg, moved, Depth(e, t, 0));
        CHECK(moved > 2.f);
        CHECK(Depth(e, t, 0) < 0.3f);
        // control: the same pull without the hold (the behaviour before this step), measured only
        EditorDoc c = d;
        float cS[3], cE[3];
        AnkleOf(c, t, 0, cS);
        for (int k = 1; k <= 8; k++) { float tg[3]; AnkleOf(c, t, 0, tg); tg[ax] = cS[ax] + sg * 0.75f * k; c.BoardFootTo(0, tg, t); c.TakeBoardBlock(); c.TakeFootLimit(); }
        AnkleOf(c, t, 0, cE);
        std::printf("    without the hold: moved %.2f cm\n", (cE[ax] - cS[ax]) * sg);
    }
}
