// 2026-12-10 (owner: "Put on the board" lays the sole flat on the deck, in the Studio's preview), on the owner's clips.
// A missing clip is reported as SKIPPED. Nothing here says what the game shows.
#include "check.h"
#include "../src/board.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
const std::string kFlatDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadFlat(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool OpenFlat(EditorDoc& d, const char* name) {
    std::string skel, text, fig, err;
    if (!ReadFlat(kFlatDir + "_skeleton.json", skel) || !ReadFlat(kFlatDir + name, text)) return false;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return ReadFlat(kFlatDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, name, err);
}
struct Sole { float tilt = 999.f, heading[3] = {0, 0, 0}, normal[3] = {0, 0, 0}; };
// the shown sole against the deck's surface under it (the same measure as the button's target)
Sole SoleAt(const EditorDoc& d, const PelvisRig& r, float t, int s) {
    Sole o;
    std::vector<FTr> cs, game;
    d.ComponentPose(t, cs, false);
    BoardFeet none;
    none.autoSeat = false;
    d.ComponentPoseWithFeet(t, none, game);
    Quat ring;
    float sign;
    BoardPose b;
    if (!d.BoardAt(t, b) || !FootRingFrame(cs.data(), game.data(), r, s, ring, sign)) return o;
    float n[3] = {1, 0, 0}, f[3] = {0, 0, 1}, up[3] = {0, 0, 1}, x[3] = {1, 0, 0};
    QRotVec(ring, n[0], n[1], n[2]); QRotVec(ring, f[0], f[1], f[2]);
    QRotVec(b.q, up[0], up[1], up[2]); QRotVec(b.q, x[0], x[1], x[2]);
    float pts[kBoardSolidPoints][3], rad[kBoardSolidPoints];
    BoardSolidPoints(cs.data(), r, s, pts, rad);
    float along = 0.f;
    for (int k = 0; k < 3; k++) along += (0.5f * (pts[0][k] + pts[2][k]) - b.p[k]) * x[k];
    const float slope = DeckKickSlope(along);
    float dt = 0.f;
    for (int k = 0; k < 3; k++) { o.normal[k] = (up[k] - slope * x[k]) / std::sqrt(1.f + slope * slope); dt += n[k] * o.normal[k]; o.heading[k] = f[k]; }
    o.tilt = std::acos(std::max(-1.f, std::min(1.f, dt))) * 57.29578f;
    return o;
}
float HeadingChange(const Sole& a, const Sole& b) {   // both headings flattened on the deck
    float u[3], v[3], du = 0.f, dv = 0.f, lu = 0.f, lv = 0.f, c = 0.f;
    for (int k = 0; k < 3; k++) { du += a.heading[k] * b.normal[k]; dv += b.heading[k] * b.normal[k]; }
    for (int k = 0; k < 3; k++) { u[k] = a.heading[k] - du * b.normal[k]; v[k] = b.heading[k] - dv * b.normal[k]; lu += u[k] * u[k]; lv += v[k] * v[k]; }
    for (int k = 0; k < 3; k++) c += u[k] * v[k] / std::sqrt(lu * lv);
    return std::acos(std::max(-1.f, std::min(1.f, c))) * 57.29578f;
}
float MovedOutsideLeg(const EditorDoc& d, const std::vector<FTr>& a, const std::vector<FTr>& b, const PelvisRig& r, int s) {
    float worst = 0.f;
    for (int i = 0; i < (int)a.size(); i++) {
        if (i == r.thigh[s] || i == r.calf[s]) continue;
        bool leg = false;
        for (int p = i; p >= 0; p = d.skeleton().parents[p]) if (p == r.thigh[s]) leg = true;
        if (leg) continue;
        worst = std::max({worst, std::fabs(a[i].px - b[i].px), std::fabs(a[i].py - b[i].py), std::fabs(a[i].pz - b[i].pz),
                          100.f * (1.f - std::fabs(a[i].qx * b[i].qx + a[i].qy * b[i].qy + a[i].qz * b[i].qz + a[i].qw * b[i].qw))});
    }
    return worst;
}
}

TEST(put_on_the_board_lays_the_sole_flat) {
    const char* names[] = {"Treflip_RGS_regular_9.sanim", "KickFlip_RGS_regular_6.sanim", "KickFlip_RGS_regular_7.sanim",
                           "Manual_RGS_regular.sanim", "Grind-BS_Smith_RGS_regular.sanim", "Ollie_RGS_regular.sanim"};
    int ran = 0, skipped = 0;
    for (const char* name : names) {
        EditorDoc base;
        if (!OpenFlat(base, name)) { std::printf("SKIPPED set flat: %s (clip, skeleton or recording missing)\n", name); skipped++; continue; }
        ran++;
        const PelvisRig r = BuildPelvisRig(base.skeleton().names, base.skeleton().parents.data(), (int)base.skeleton().names.size());
        int tried = 0, flat = 0, notFlat = 0, over = 0, edge = 0, refused = 0, changedOnRefusal = 0;
        float worstTilt = 0.f, worstHead = 0.f, worstOther = 0.f, worstDeeper = 0.f, tiltBefore = 0.f, overGap = 0.f, overTilt = 0.f;
        std::string reasons;
        int higher = 0;
        float worstHigher = 0.f;
        for (float u : {0.1f, 0.3f, 0.5f, 0.7f, 0.9f}) for (int s = 0; s < 2; s++) for (int spoil = 0; spoil < 2; spoil++) {
            const float t = base.KeyTime(u * base.clip().duration);
            EditorDoc d = base;
            BoardPose b;
            if (!d.BoardAt(t, b) || d.LockedAt(t) || d.LegFrozenAt(r.foot[s], t)) continue;
            std::vector<FTr> cs;
            d.ComponentPose(t, cs, false);
            if (SoleOverDeckTop(cs.data(), r, s, b).inside < 2) continue;
            if (spoil) { d.BoardFootRollBy(s, 25.f, t); d.BoardFootLiftBy(s, 20.f, t); d.BoardFootTurnBy(s, 25.f, t); d.TakeBoardBlock(); }
            d.ComponentPose(t, cs, false);
            const Sole before = SoleAt(d, r, t, s);
            const float gap0 = SoleOverDeckTop(cs.data(), r, s, b).gap;
            const float depth0 = BoardPenetration(cs.data(), r, s, b);
            const std::string json = ClipToJson(d.clip());
            const EditorDoc::State state = d.SaveState();
            const char* why = nullptr;
            tried++;
            if (!d.BoardFootSetDown(s, t, &why)) {
                refused++;
                if (reasons.find(why) == std::string::npos) reasons += std::string("\n    refused: ") + why;
                if (ClipToJson(d.clip()) != json) changedOnRefusal++;
                continue;
            }
            const std::string said = why ? why : "";
            std::vector<FTr> now;
            d.ComponentPose(t, now, false);
            const Sole after = SoleAt(d, r, t, s);
            const SoleTop top = SoleOverDeckTop(now.data(), r, s, b);
            // never left farther over the deck than it was (a sole that was inside the deck comes up to it: not this)
            const float up = top.gap - std::max(gap0, 0.f);
            if (top.gap >= kSoleTopTouch && up > 0.05f) { higher++; worstHigher = std::max(worstHigher, up); }
            worstOther = std::max(worstOther, MovedOutsideLeg(d, cs, now, r, s));
            worstDeeper = std::max(worstDeeper, BoardPenetration(now.data(), r, s, b) - std::max(0.3f, depth0));
            if (said.empty()) {
                flat++;
                tiltBefore = std::max(tiltBefore, before.tilt);
                worstTilt = std::max(worstTilt, after.tilt);
                worstHead = std::max(worstHead, HeadingChange(before, after));
                CHECK(top.gap >= -0.1f && top.gap < kSoleTopTouch);
            } else if (said.rfind("lowered as far", 0) == 0) { over++; overGap = std::max(overGap, top.gap); overTilt = std::max(overTilt, after.tilt); }
            else if (said.rfind("as flat as", 0) == 0) notFlat++;
            else edge++;
            // undo, as the app records it: the clip comes back as it was
            d.CheckpointState(state, "put the foot on the board");
            d.Undo();
            CHECK(ClipToJson(d.clip()) == json);
        }
        std::printf("    ends farther over the deck than before: %d (worst %.1f cm more)\n", higher, worstHigher);
        CHECK(higher == 0);
        CHECK(changedOnRefusal == 0);
        CHECK(worstTilt <= 2.f);
        CHECK(worstOther < 0.01f);
        CHECK(worstDeeper < 0.01f);
        std::printf("set flat %s: %d tries, %d flat on the deck (tilt up to %.1f before, %.2f after; toes' heading moved up to %.1f deg), %d not fully flat, %d stopped over the deck, %d at the edge, %d refused; rest of the body moved %.4f\n",
                    name, tried, flat, tiltBefore, worstTilt, worstHead, notFlat, over, edge, refused, worstOther);
        if (over || !reasons.empty()) std::printf("    stopped over: up to %.1f cm over the top, %.1f deg from flat%s\n", overGap, overTilt, reasons.c_str());
    }
    std::printf("set flat: %d clips checked, %d SKIPPED\n", ran, skipped);
}
