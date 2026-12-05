// 2026-12-05 (owner): "Feet snap the board" off on a grind clip: the legs are posed freely (IK, keys), like other bones.
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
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
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
    if (!d.LoadSkeleton(Skel(), err) || !d.LoadFigure(BentFigure(), v, err)) return false;
    d.NewClip(v);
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

TEST(snap_off_makes_grind_legs_editable) {
    EditorDoc d;
    CHECK(Open(d));
    CHECK(d.BoardFeetOn() && !d.IsEditable(RIdx("AMXX_L_Foot")));
    d.SetFeetSnap(false, 0.f);
    CHECK(!d.BoardFeetOn());
    for (const char* n : kLeg) CHECK(d.IsEditable(RIdx(n)));
    CHECK(d.Undo());
    CHECK(d.BoardFeetOn() && !d.IsEditable(RIdx("AMXX_L_Foot")));
}

TEST(snap_off_feet_stay_where_they_were) {
    for (const bool withPelvis : {false, true}) {
        EditorDoc d;
        CHECK(Open(d));
        d.clip().boardFeet.knee[0] = 20.f;
        d.clip().boardFeet.slide[0][1] = 6.f;
        d.clip().boardFeet.turn[1] = 25.f;
        if (withPelvis) d.clip().pelvis.push_back(PosKey{0.f, {2.f, -1.f, -8.f}, true});
        std::vector<FTr> before, after;
        d.ComponentPose(0.f, before, false);
        d.SetFeetSnap(false, 0.f);
        d.ComponentPose(0.f, after, false);
        CHECK(!HasBoardFeet(d.clip()) && !d.clip().boardFeet.snap);
        CHECK(!d.clip().tracks.empty());
        CHECK(LegGap(before, after) < 0.2f);
    }
}

TEST(snap_off_is_kept_in_the_file) {
    EditorDoc d;
    CHECK(Open(d));
    d.SetFeetSnap(false, 0.f);
    d.SetPending(RIdx("AMXX_L_Thigh"), QFromRotatorDeg(0, 20, 0));
    d.CommitKey(0.f);
    std::string err;
    const std::string text = d.SaveText(err);
    CHECK(!text.empty());
    Clip back;
    CHECK(ParseClip(text, "g", back, err));
    CHECK(!back.boardFeet.snap && back.tracks.size() == 1 && back.tracks[0].bone == "AMXX_L_Thigh");
    EditorDoc again;
    CHECK(Open(again) && again.OpenClip(text, "g.sanim", err));
    CHECK(again.IsEditable(RIdx("AMXX_L_Foot")) && !again.HasLockedTracks());
}

TEST(snap_off_animated_clip_keys_the_feet_over_time) {
    EditorDoc d;
    CHECK(Open(d));
    d.SetHold(false, 0.f);
    d.SetFeetSnap(false, 0.f);
    const int foot = RIdx("AMXX_L_Foot"), thigh = RIdx("AMXX_L_Thigh");
    std::vector<FTr> start, moved;
    d.ComponentPose(0.5f, start, false);
    const float target[3] = {start[foot].px, start[foot].py + 8.f, start[foot].pz + 5.f};
    d.IkBegin(foot, 0.5f);
    CHECK(d.IkMoveJoint(foot, target, false, true, 0.5f));
    d.IkEnd();
    d.CommitKey(0.5f);
    CHECK(d.KeyTimes(thigh).size() >= 2);   // the key at 0.5 s (and the start's)
    d.ComponentPose(0.5f, moved, false);
    CHECK(D(moved[foot], start[foot]) > 4.f);
}

// 2026-12-05 (owner): turning the snap on again must not change the pose
TEST(snap_back_on_keeps_the_pose) {
    EditorDoc d;
    CHECK(Open(d));
    d.SetFeetSnap(false, 0.f);
    d.SetPending(RIdx("AMXX_L_Thigh"), QFromRotatorDeg(0, 30, 0));
    d.CommitKey(0.f);
    std::vector<FTr> posed, now;
    d.ComponentPose(0.f, posed, false);
    d.SetFeetSnap(true, 0.f);
    d.ComponentPose(0.f, now, false);
    CHECK(d.BoardFeetOn() && d.clip().tracks.size() == 1 && !d.HasLockedTracks());
    CHECK(LegGap(posed, now) < 0.01f);
    d.SetFeetSnap(false, 0.f);
    d.ComponentPose(0.f, now, false);
    CHECK(LegGap(posed, now) < 0.01f);
    d.SetFeetSnap(true, 0.f);
    d.ResetFeet();
    CHECK(d.clip().tracks.empty() && !HasBoardFeet(d.clip()));
}

// snap on with Held Pose off: the board handles key the settings over time
TEST(feet_keys_written_by_the_handles_when_not_held) {
    EditorDoc d;
    CHECK(Open(d));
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

// the owner's own grind clips, each on its recording (with the deck): switching the snap off must move nothing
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
        for (const float t : {0.f, d.clip().duration * 0.5f}) {
            EditorDoc one = d;
            std::vector<FTr> before, after;
            one.ComponentPose(t, before, false);
            const bool exact = one.SetFeetSnap(false, t);
            one.ComponentPose(t, after, false);
            const float gap = LegGap(before, after);
            std::printf("snap off, %s at %.2f s: legs move %.3f cm\n", fd.cFileName, t, gap);
            CHECK(gap < (exact ? 0.2f : 8.f));   // not exact: a leg at the end of its reach (said to the user)
            if (!exact) std::printf("  (not exact, said to the user)\n");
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
