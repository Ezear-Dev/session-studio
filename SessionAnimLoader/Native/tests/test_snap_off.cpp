// 2026-12-05 (owner): "Feet snap the board" off on a grind clip: the legs are posed freely (IK, keys), like other bones.
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/ik.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <windows.h>

namespace {
int RIdx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float D(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
std::string Skel() {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    return SkeletonToJson(s);
}
std::string BentFigure() {   // both knees bent 40 degrees (so that the legs can fold)
    FigureRec r; r.figure = "Grind-BS_Smith_RGS_regular"; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == RIdx("AMXX_L_Calf") || b == RIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
    }
    return FigureToJson(r);
}
bool Open(EditorDoc& d) {
    std::string err;
    // 2026-12-08: free legs (snap off, leg keys) exist only in tricks and landings now: a trick clip on the grind recording,
    // snap on as a grind used to start
    FigureVariant v; v.state = ST_Landing; v.trick = "BS_Smith";   // 2026-12-09: tricks follow the game too: a landing
    if (!d.LoadSkeleton(Skel(), err) || !d.LoadFigure(BentFigure(), v, err)) return false;
    d.NewClip(v);
    d.clip().boardFeet.snap = true;
    SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    return true;
}
const char* kLeg[] = {"AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot", "AMXX_R_Thigh", "AMXX_R_Calf", "AMXX_R_Foot"};
// biggest distance between the two poses over the knees and ankles
float LegGap(const std::vector<FTr>& a, const std::vector<FTr>& b) {
    float g = 0.f;
    for (const char* n : {"AMXX_L_Calf", "AMXX_L_Foot", "AMXX_L_Toe0", "AMXX_R_Calf", "AMXX_R_Foot", "AMXX_R_Toe0"})
        g = std::fmax(g, D(a[RIdx(n)], b[RIdx(n)]));
    return g;
}
}   // namespace

// snap on with Held Pose off: the board handles key the settings over time
TEST(feet_keys_written_by_the_handles_when_not_held) {
    EditorDoc d;
    CHECK(Open(d));
    d.clip().states = ST_Grind;   // 2026-12-08: the board handles' keys on a grind (a trick is never held)
    d.SetHold(true, 0.f);
    d.SetHold(false, 0.f);
    const int foot = RIdx("AMXX_L_Foot");
    d.BoardFootTurnBy(0, 20.f, 0.5f);
    CHECK((d.KeyTimes(foot) == std::vector<float>{0.f, 0.5f}));
    CHECK(d.FeetAt(0.f).turn[0] == 0.f && d.FeetAt(0.5f).turn[0] == 20.f);
    CHECK(d.FeetAt(0.25f).turn[0] > 1.f && d.FeetAt(0.25f).turn[0] < 19.f);
    CHECK(d.KeyTimes(RIdx("AMXX_R_Foot")).empty());
    std::string err;
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(!text.empty() && ParseClip(text, "g", back, err));
    CHECK(back.feetA[0].size() == 2 && back.feetB[0].size() == 2 && back.feetA[1].empty());
    CHECK(ClipToJson(back) == text);
    CHECK_NEAR(EvalBoardFeet(back, 0.5f, true).turn[0], 20.0, 1e-3);
    CHECK(d.MoveKeysBones({foot}, 0.5f, 0.8f));
    CHECK(d.FeetAt(0.8f).turn[0] == 20.f);
    d.DeleteKeysBones({foot}, 0.8f);
    CHECK(d.KeyTimes(foot).size() == 1);
    d.BoardFootTurnBy(0, 10.f, 0.6f);
    d.SetHold(true, 0.6f);   // held again: the values seen there, constant
    CHECK(d.clip().feetA[0].empty() && d.clip().boardFeet.turn[0] == 10.f);
}

TEST(feet_keys_play_in_game_over_time) {
    Clip c;
    std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1,"loop":false},"tracks":{},"boardFeet":{"left":{"keys":[{"t":0,"knee":0,"interp":"linear"},{"t":1,"knee":30,"slide":[2,-4],"interp":"linear"}]}}})", "k", c, err));
    CHECK(HasBoardFeet(c));
    const BoardFeet f = EvalBoardFeet(c, 0.5f, false);
    CHECK_NEAR(f.knee[0], 15.0, 1e-3);
    CHECK_NEAR(f.slide[0][1], -2.0, 1e-3);
    CHECK(f.knee[1] == 0.f && f.snap);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"keys":[{"t":2,"knee":0}]}}})", "k", c, err));
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"keys":[{"t":0,"knee":200}]}}})", "k", c, err));
}

// the owner's own grind clips, each on its recording (with the deck)
TEST(snap_off_on_the_real_grind_clips) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& path, std::string& out) {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        out.clear();
        char buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) out.append(buf, n);
        std::fclose(f);
        return true;
    };
    std::string skel, err;
    if (!read(dir + "_skeleton.json", skel)) return;   // another machine: skipped
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "Grind-*.sanim").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int seen = 0;
    do {
        std::string text;
        EditorDoc d;
        if (!read(dir + fd.cFileName, text) || !d.LoadSkeleton(skel, err) || !d.OpenClip(text, fd.cFileName, err)) continue;
        if (!d.clip().boardFeet.snap || !d.clip().boardFeet.Any()) continue;
        {   // an older file is written back as it was
            std::string plain = text;
            plain.erase(std::remove(plain.begin(), plain.end(), '\r'), plain.end());
            Clip c;
            // (the board feet part: key rotations may change in their last digit when read and written again)
            CHECK(ParseClip(text, fd.cFileName, c, err));
            const std::string js = ClipToJson(c);
            const size_t a = plain.find("boardFeet"), b = js.find("boardFeet");
            CHECK(a != std::string::npos && b != std::string::npos && plain.substr(a) == js.substr(b));
        }
        const FigureVariant v = VariantOfClip(d.clip());
        std::string fig;
        if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, fd.cFileName, err)) continue;
        // 2026-12-08 (owner: never stop the game from holding the feet on the board): the snap off only stops seating the
        // soles on the deck; the moves stay moves from the game's feet, no leg key is made, the handles stay
        for (const float t : {0.f, d.clip().duration * 0.5f}) {
            EditorDoc one = d;
            std::vector<FTr> before, after;
            one.ComponentPose(t, before, false);
            const size_t tracks = one.clip().tracks.size();
            const BoardFeet was = one.FeetAt(t);
            CHECK(one.SetFeetSnap(false, t));
            one.ComponentPose(t, after, false);
            const BoardFeet now = one.FeetAt(t);
            CHECK(one.clip().tracks.size() == tracks && one.BoardFeetOn() && one.FeetRiseMode());
            for (int s = 0; s < 2; s++) CHECK(now.knee[s] == was.knee[s] && now.slide[s][0] == was.slide[s][0] && now.turn[s] == was.turn[s]);
            std::printf("snap off, %s at %.2f s: legs move %.3f cm (not seated on the deck any more)\n", fd.cFileName, t, LegGap(before, after));
            CHECK(one.Undo() && one.clip().boardFeet.snap);
            seen++;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::printf("snap off: %d checks on real grind clips\n", seen);
}

// a keyed foot rising from zero must not jump onto the deck once the value leaves zero
TEST(feet_keys_from_zero_do_not_jump) {
    std::string err;
    EditorDoc probe;
    CHECK(Open(probe));
    std::vector<FTr> cs;
    probe.ComponentPose(0.f, cs, false);
    FigureRec r; r.figure = "Grind-BS_Smith_RGS_regular"; r.bones = 70;
    BoardPose deck;   // flat, 1 cm lower than where the left toe bone is: the snap has something to do
    deck.q = QFromRotatorDeg(90, 0, 0);
    const FTr& toe = cs[RIdx("AMXX_L_Toe0")];
    const FTr& other = cs[RIdx("AMXX_R_Toe0")];
    deck.p[0] = 0.5f * (toe.px + other.px); deck.p[1] = 0.5f * (toe.py + other.py); deck.p[2] = toe.pz - 5.f;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        r.board.push_back(deck);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == RIdx("AMXX_L_Calf") || b == RIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
    }
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
    EditorDoc d;
    CHECK(d.LoadSkeleton(Skel(), err) && d.LoadFigure(FigureToJson(r), v, err));
    d.NewClip(v);
    d.SetHold(false, 0.f);
    d.BoardFootTurnBy(0, 10.f, 0.5f);
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    d.ComponentPose(0.02f, b, false);
    CHECK(d.FeetAt(0.f).Side(0) && !d.FeetAt(0.f).Side(1));
    CHECK(LegGap(a, b) < 0.1f);
    CHECK(!d.clip().boardFeet.placed[0]);
}

// owner's report (2026-12-05): Held Pose off, snap off, an arm keyed mid-clip, snap on again: the arm keys must stay
TEST(snap_back_on_keeps_the_arm_keys) {
    EditorDoc d;
    CHECK(Open(d));
    d.SetHold(false, 0.f);
    d.SetFeetSnap(false, 0.f);
    const int arm = RIdx("AMXX_R_UpperArm");
    d.SetPending(arm, QFromRotatorDeg(0, 45, 0));
    d.CommitKey(0.9f);
    const std::vector<float> keys = d.KeyTimes(arm);
    CHECK(keys.size() == 2);
    d.SetFeetSnap(true, 0.9f);
    CHECK(d.KeyTimes(arm) == keys && !d.IsHold());
    bool row = false;
    for (const auto& g : d.KeyGroups(false)) for (int b : g.bones) row = row || b == arm;
    CHECK(row && d.KeyTimesBones({arm}) == keys);
    std::string err;
    const std::string text = d.SaveText(err);
    EditorDoc again;
    CHECK(Open(again) && again.OpenClip(text, "g.sanim", err));
    CHECK(again.KeyTimes(arm) == keys && !again.IsHold());
}

// ---- step 3b: attached / free feet with the snap on
namespace {
// the owner's own BS Smith recording (a real skater on a real deck); false on another machine: the test is skipped
bool OpenOnDeck(EditorDoc& d) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& path, std::string& out) {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        out.clear();
        char buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) out.append(buf, n);
        std::fclose(f);
        return true;
    };
    std::string skel, fig, err;
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "_figures/" + FigureKey(v) + ".json", fig)) return false;
    v.state = ST_Landing;   // 2026-12-08 (see Open)
    if (!d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return false;
    d.NewClip(v);
    d.clip().boardFeet.snap = true;
    SetClipExtraBool(d.clip(), "lockEnds", false);   // the start of a trick is locked to the game's pose
    BoardPose deck;
    return d.BoardAt(0.f, deck);
}
int BoneNamed(const EditorDoc& d, const char* n) { const auto& v = d.skeleton().names; for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
void DeckUp(const EditorDoc& d, float up[3]) {
    BoardPose dk;
    d.BoardAt(0.f, dk);
    up[0] = up[1] = 0.f; up[2] = 1.f;
    QRotVec(dk.q, up[0], up[1], up[2]);
}
float Height(const EditorDoc& d, const FTr& p) {   // along the deck's up
    float up[3];
    DeckUp(d, up);
    return p.px * up[0] + p.py * up[1] + p.pz * up[2];
}
// pull the foot by "lift" cm along the deck's up with the leg IK and key it
bool Pull(EditorDoc& d, const char* foot, float lift, float t) {
    const int b = BoneNamed(d, foot);
    d.SetEditTime(t);
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    float up[3];
    DeckUp(d, up);
    const float target[3] = {cs[b].px + up[0] * lift, cs[b].py + up[1] * lift, cs[b].pz + up[2] * lift};
    d.IkBegin(b, t);
    const bool ok = d.IkMoveJoint(b, target, false, true, t);
    d.IkEnd();
    if (ok) d.CommitKey(t);
    return ok;
}
}   // namespace

TEST(step3b_roll_turns_the_foot_about_its_length) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    PelvisRig r = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), d.BoneCount());
    b = a;
    BoardFeet f;
    f.roll[0] = 8.f;
    CHECK(ApplyBoardFeet(b.data(), d.BoneCount(), r, f));
    CHECK(D(a[r.foot[0]], b[r.foot[0]]) < 0.01f && D(a[r.toe[0]], b[r.toe[0]]) < 0.01f);
    CHECK(std::fabs(QDot(TrQ(a[r.foot[0]]), TrQ(b[r.foot[0]]))) < 0.9999f);
}

// the owner's clips that hold feet keys are written back with the same board feet
TEST(feet_keys_of_the_installed_clips_round_trip) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "Grind-*.sanim").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        FILE* in = std::fopen((dir + fd.cFileName).c_str(), "rb");
        if (!in) continue;
        std::string text;
        char buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof(buf), in)) > 0;) text.append(buf, n);
        std::fclose(in);
        text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
        Clip c;
        std::string err;
        if (!ParseClip(text, fd.cFileName, c, err) || !HasFeetKeys(c)) continue;
        const std::string js = ClipToJson(c);
        std::printf("feet keys round trip: %s\n", fd.cFileName);
        CHECK(js.substr(js.find("boardFeet")) == text.substr(text.find("boardFeet")));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// 2026-12-06 (owner clip BS Smith _5): under a far moved and turned pelvis, leg keys alone cannot put the knee back:
// the knee turn of the clip completes them, and the thigh and shin keep their twist
namespace {
float TurnGap(const std::vector<FTr>& a, const std::vector<FTr>& b) {   // degrees, thighs and calves
    float g = 0.f;
    for (const char* n : {"AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_R_Thigh", "AMXX_R_Calf"}) {
        const FTr &x = a[RIdx(n)], &y = b[RIdx(n)];
        const float d = std::fabs(x.qx * y.qx + x.qy * y.qy + x.qz * y.qz + x.qw * y.qw);
        g = std::fmax(g, 2.f * std::acos(std::fmin(d, 1.f)) * 57.29578f);
    }
    return g;
}
}   // namespace

// 2026-12-07 (owner: the foot ring flung the foot to its limit): a step with a negative w is the same rotation
TEST(ring_step_sign_does_not_add_a_full_turn) {
    const float ax[3] = {0.24f, 0.11f, 0.97f};
    float n = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    const float u[3] = {ax[0] / n, ax[1] / n, ax[2] / n};
    for (const float deg : {-40.f, -3.f, 0.5f, 7.f, 90.f}) {
        const Quat q = AxisAngleDeg(u, deg);
        CHECK_NEAR(TwistAboutDeg(q, u), deg, 1e-3);
        CHECK_NEAR(TwistAboutDeg(Quat{-q.x, -q.y, -q.z, -q.w}, u), deg, 1e-3);
    }
}

