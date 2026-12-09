// 2026-12-07: "Lock knee" and the foot pulled with a moved pelvis
#include "check.h"
#include "../src/board.h"
#include "../src/figure.h"
#include "../src/skeleton.h"
#include "../src/trick.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/ik.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace {
int LIdx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float Gap(const FTr& a, const float* p) { const float x = a.px - p[0], y = a.py - p[1], z = a.pz - p[2]; return std::sqrt(x * x + y * y + z * z); }
float Gap(const FTr& a, const FTr& b) { return Gap(a, &b.px); }
void P3(const FTr& a, float* p) { p[0] = a.px; p[1] = a.py; p[2] = a.pz; }

// a grind with both knees bent 40 degrees (so that the legs can move every way) and a flat deck
bool Setup(EditorDoc& d, bool snap, float deckZ = 7.f, Quat deckQ = QIdent) {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    FigureRec r; r.figure = "Grind-BS_Smith_RGS_regular"; r.bones = (int)s.names.size();
    for (int i = 0; i <= 90; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(0.f);
        for (int b = 0; b < r.bones; b++) r.frames.push_back(b == LIdx("AMXX_L_Calf") || b == LIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
        BoardPose bp{}; bp.p[2] = deckZ; bp.q = deckQ;
        r.board.push_back(bp);
    }
    std::string err;
    FigureVariant v; v.state = snap ? ST_Grind : ST_Landing; v.trick = "BS_Smith";   // 2026-12-08: free feet are a landing's now (2026-12-09)
    if (!d.LoadSkeleton(SkeletonToJson(s), err) || !d.LoadFigure(FigureToJson(r), v, err)) { std::puts(err.c_str()); return false; }
    d.NewClip(v);
    d.clip().boardFeet.snap = snap;
    if (!snap) SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    return true;
}
} // namespace

TEST(lock_knee_solver_never_moves_or_inverts_the_knee) {
    FTr hip{0, 0, 0, 1, 0, 0, 90, 0, 1, 1, 1, 0}, knee = hip, ankle = hip;
    knee.pz = 48; knee.px = 8; ankle.pz = 8; ankle.px = -2;
    float prev[3] = {ankle.px, ankle.py, ankle.pz};
    float worst = 0.f;
    // all round the knee, 2 degrees at a time, through the straight leg and behind it
    for (int i = 0; i <= 180; i++) {
        const float a = i * 2.f * 3.14159265f / 180.f;
        const float target[3] = {knee.px + 40.f * std::sin(a), knee.py + 3.f, knee.pz - 40.f * std::cos(a)};
        Quat u, f, e; float got[3];
        CHECK(SolveLockedKnee(hip, knee, ankle, target, true, u, f, e, got));
        const float shin = Gap(knee, ankle);
        CHECK_NEAR(Gap(knee, got), shin, 1e-3);
        // the thigh only turns about its own length: the knee stays
        float th[3] = {knee.px - hip.px, knee.py - hip.py, knee.pz - hip.pz};
        QRotVec(QMul(u, QInv(TrQ(hip))), th[0], th[1], th[2]);
        CHECK(std::fabs(hip.px + th[0] - knee.px) + std::fabs(hip.pz + th[2] - knee.pz) < 1e-2f);
        const float step = std::sqrt((got[0] - prev[0]) * (got[0] - prev[0]) + (got[1] - prev[1]) * (got[1] - prev[1]) + (got[2] - prev[2]) * (got[2] - prev[2]));
        if (i > 0 && i < 180) worst = std::fmax(worst, step);
        for (int k = 0; k < 3; k++) prev[k] = got[k];
    }
    CHECK(worst < 70.f);   // one jump at most where the target passes behind the fully folded leg
}

// on the real recordings of this PC's game (skipped without them)
TEST(lock_knee_foot_on_the_board) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); };
    const std::string skel = read(dir + "_skeleton.json");
    int tried = 0;
    float worstLocked = 0.f, freeSum = 0.f, lockedSum = 0.f;
    for (const char* grind : {"BS_50-50", "BS_Smith", "BS_Boardslide", "BS_Tail", "BS_Blunt", "BS_Noseslide", "FS_Crooked"}) {
        FigureVariant v; v.state = ST_Grind; v.trick = grind;
        const std::string fig = read(dir + "_figures/" + FigureKey(v) + ".json");
        EditorDoc d;
        std::string err;
        if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) continue;
        d.NewClip(v);
        const float t = d.HeldViewTime();
        d.SetEditTime(t);
        for (int side = 0; side < 2; side++)
            for (const float step : {2.5f, -2.5f}) {
                const char* pre = side == 0 ? "AMXX_L_" : "AMXX_R_";
                int foot = -1, calf = -1;
                for (int b = 0; b < d.BoneCount(); b++) {
                    if (d.skeleton().names[b] == std::string(pre) + "Foot") foot = b;
                    if (d.skeleton().names[b] == std::string(pre) + "Calf") calf = b;
                }
                BoardPose deck;
                if (!d.BoardAt(t, deck)) continue;
                float along[3] = {1.f, 0.f, 0.f};
                QRotVec(deck.q, along[0], along[1], along[2]);
                std::vector<FTr> a, b;
                EditorDoc free = d, locked = d;
                free.ComponentPose(t, a, false);
                float target[3]; P3(a[foot], target);
                for (int k = 0; k < 3; k++) target[k] += step * along[k];
                if (!free.BoardFootTo(side, target, t)) continue;
                free.ComponentPose(t, b, false);
                const float freeKnee = Gap(a[calf], b[calf]);
                locked.lockKnee = true;
                locked.BoardKneeLockBegin(side, t);
                CHECK(locked.BoardFootTo(side, target, t));
                locked.IkEnd();
                locked.ComponentPose(t, b, false);
                const float lockedKnee = Gap(a[calf], b[calf]);
                worstLocked = std::fmax(worstLocked, lockedKnee);
                freeSum += freeKnee; lockedSum += lockedKnee;
                tried++;
            }
    }
    if (!tried) return;
    std::printf("lock knee on the board, %d slides of 2.5 cm: knee moved on average %.2f cm locked against %.2f free, worst %.2f", tried, lockedSum / tried, freeSum / tried, worstLocked);
    std::puts("");
    CHECK(lockedSum < 0.5f * freeSum);
    CHECK(worstLocked < 1.5f);
}

// a free foot keyed next to the deck attaches again: exactly the same with "Lock knee" on (real recordings)
TEST(lock_knee_does_not_change_the_re_attach) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); };
    const std::string skel = read(dir + "_skeleton.json");
    int attached = 0;
    for (const char* grind : {"BS_50-50", "BS_Smith", "BS_Boardslide", "BS_Tail", "BS_Blunt", "BS_Noseslide", "FS_Crooked"}) {
        FigureVariant v; v.state = ST_Grind; v.trick = grind;
        const std::string fig = read(dir + "_figures/" + FigureKey(v) + ".json");
        EditorDoc d;
        std::string err;
        if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) continue;
        d.NewClip(v);
        const float t = d.HeldViewTime();
        for (int side = 0; side < 2; side++) {
            int foot = -1;
            for (int b = 0; b < d.BoneCount(); b++) if (d.skeleton().names[b] == (side == 0 ? "AMXX_L_Foot" : "AMXX_R_Foot")) foot = b;
            std::string out[2];
            for (int lk = 0; lk < 2; lk++) {
                EditorDoc one = d;
                one.SetEditTime(t);
                one.Detach(side, t);
                std::vector<FTr> cs;
                one.ComponentPose(t, cs, false);
                float to[3]; P3(cs[foot], to); to[0] += 2.f; to[2] += 1.f;
                // a stale knee from an earlier gesture must not count either
                one.lockKnee = lk != 0;
                one.BoardKneeLockBegin(side, t);
                const bool free = one.lockKnee;
                one.lockKnee = false;
                one.IkBegin(foot, t);
                if (!one.IkMoveJoint(foot, to, true, false, t)) continue;
                one.lockKnee = free;
                one.CommitKey(t);
                one.IkEnd();
                out[lk] = ClipToJson(one.clip());
                if (lk == 0 && one.BoardLeg(foot)) attached++;
            }
            CHECK(out[0] == out[1]);
        }
    }
    if (!skel.empty()) std::printf("re-attach with Lock knee on and off: same clips, %d feet attached again", attached), std::puts("");
}

// the inspector's "knee" slider on a foot attached to the board: it sets the clip's knee turn
TEST(knee_slider_turns_the_knee_of_a_foot_on_the_board) {
    EditorDoc free, d;
    CHECK(Setup(free, false));
    std::vector<FTr> f;
    free.ComponentPose(free.HeldViewTime(), f, false);
    const float deckZ = f[LIdx("AMXX_L_Foot")].pz - 8.f;   // the deck under the made-up feet, so the legs stay bent
    CHECK(Setup(d, true, deckZ));
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    const int foot = LIdx("AMXX_L_Foot"), calf = LIdx("AMXX_L_Calf");
    CHECK(d.BoardLeg(foot));
    std::vector<FTr> a, b;
    CHECK(d.BoardKneeSet(0, 1.f, t));   // (this made-up pose is off the deck: the first value seats the foot)
    d.ComponentPose(t, a, false);
    CHECK(d.BoardKneeSet(0, 30.f, t));
    d.ComponentPose(t, b, false);
    CHECK(Gap(a[calf], b[calf]) > 3.f && Gap(a[foot], b[foot]) < 0.1f);
    CHECK_NEAR(d.FeetAt(t).knee[0], 30.f, 1e-3);
    CHECK_NEAR(d.FeetAt(t).knee[1], 0.f, 1e-3);
    CHECK(d.BoardKneeSet(0, 500.f, t));   // what a clip file accepts
    CHECK_NEAR(d.FeetAt(t).knee[0], kKneeOutMax, 1e-3);
    CHECK(d.BoardKneeSet(0, 1.f, t));
    d.ComponentPose(t, b, false);
    CHECK(Gap(a[calf], b[calf]) < 0.05f);
}
