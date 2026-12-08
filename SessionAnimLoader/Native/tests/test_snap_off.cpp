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
    FigureVariant v; v.state = ST_Trick; v.trick = "BS_Smith";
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
    v.state = ST_Trick;   // 2026-12-08 (see Open)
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

TEST(step3b_lifted_high_the_foot_comes_free_and_back_near_it_attaches) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    const int foot = BoneNamed(d, "AMXX_L_Foot");
    d.SetEditTime(0.f);
    CHECK(d.BoardLeg(foot) && !d.FreeSide(0, 0.f) && !d.IsEditable(foot));   // untouched: board handles, as before
    std::vector<FTr> cs, now;
    d.ComponentPose(0.f, cs, false);
    float n[3];
    DeckUp(d, n);
    const float up[3] = {cs[foot].px + n[0] * 40.f, cs[foot].py + n[1] * 40.f, cs[foot].pz + n[2] * 40.f};
    CHECK(d.BoardFootLiftTo(0, up, 0.f));
    CHECK(d.TakeDetached() && d.FreeSide(0, 0.f) && d.IsEditable(foot) && !d.BoardLeg(foot));
    d.ComponentPose(0.f, now, false);
    CHECK(D(now[foot], cs[foot]) < 0.5f);   // coming free moves nothing
    CHECK(Pull(d, "AMXX_L_Foot", 12.f, 0.f));   // far above: stays free
    CHECK(d.FreeSide(0, 0.f));
    std::vector<FTr> high;
    d.ComponentPose(0.f, high, false);
    const float rose = Height(d, high[foot]) - Height(d, cs[foot]);
    CHECK(rose > 5.f);
    CHECK(Pull(d, "AMXX_L_Foot", 1.f - rose, 0.f));   // back near the deck
    CHECK(!d.FreeSide(0, 0.f) && d.BoardLeg(foot) && d.FeetAt(0.f).Side(0));
    std::string err;
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(!text.empty() && ParseClip(text, "g", back, err) && (back.boardFeet.placed[0] || EvalBoardFeet(back, 0.f, false).placed[0]));   // a trick: keyed
}

TEST(step3b_off_the_edge_the_foot_comes_free) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    std::vector<FTr> cs;
    d.ComponentPose(0.f, cs, false);
    const int foot = BoneNamed(d, "AMXX_L_Foot");
    BoardPose dk;
    d.BoardAt(0.f, dk);
    float across[3] = {0.f, 1.f, 0.f};
    QRotVec(dk.q, across[0], across[1], across[2]);
    const float out[3] = {cs[foot].px + across[0] * 40.f, cs[foot].py + across[1] * 40.f, cs[foot].pz + across[2] * 40.f};
    CHECK(d.BoardFootTo(0, out, 0.f));
    CHECK(d.FreeSide(0, 0.f));
}

TEST(step3b_a_posed_foot_stays_put_when_the_snap_comes_on) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    d.SetFeetSnap(false, 0.f);
    CHECK(Pull(d, "AMXX_L_Foot", 12.f, 0.f));
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    d.SetFeetSnap(true, 0.f);
    d.ComponentPose(0.f, b, false);
    CHECK(LegGap(a, b) < 0.01f && d.FreeSide(0, 0.f) && !d.FreeSide(1, 0.f));
}

TEST(step3b_attached_state_over_time_and_roll) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    d.SetHold(false, 0.f);
    d.BoardFootRollBy(0, 30.f, 0.f);
    CHECK(d.FeetAt(0.f).roll[0] == kFootRollMax);
    std::vector<FTr> cs;
    d.ComponentPose(0.8f, cs, false);
    const int foot = BoneNamed(d, "AMXX_L_Foot");
    float n[3];
    DeckUp(d, n);
    const float up[3] = {cs[foot].px + n[0] * 40.f, cs[foot].py + n[1] * 40.f, cs[foot].pz + n[2] * 40.f};
    CHECK(d.BoardFootLiftTo(0, up, 0.8f));
    CHECK(!d.FreeSide(0, 0.f) && d.FreeSide(0, 0.8f));
    std::string err;
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(!text.empty() && ParseClip(text, "g", back, err));
    // (key rotations may differ in their last digit when read and written again)
    CHECK(ClipToJson(back).substr(ClipToJson(back).find("boardFeet")) == text.substr(text.find("boardFeet")));
    CHECK(EvalBoardFeet(back, 0.f, false).on[0] == 1.f && !EvalBoardFeet(back, 0.8f, false).Side(0));
    // a 3a key (no "on", no "roll") reads as attached
    Clip old;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"keys":[{"t":0,"knee":5}]}}})", "k", old, err));
    CHECK(EvalBoardFeet(old, 0.f, false).Side(0) && EvalBoardFeet(old, 0.f, false).roll[0] == 0.f);
}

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

// attaching in the middle of a clip must not snap the foot posed at its start
TEST(step3b_attaching_mid_clip_leaves_the_start_alone) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    d.SetHold(false, 0.f);
    d.SetFeetSnap(false, 0.f);
    const int foot = BoneNamed(d, "AMXX_L_Foot");
    std::vector<FTr> cs, start, now;
    d.ComponentPose(0.f, cs, false);
    CHECK(Pull(d, "AMXX_L_Foot", 12.f, 0.f));
    d.SetFeetSnap(true, 0.f);
    d.ComponentPose(0.f, start, false);
    d.ComponentPose(0.8f, now, false);
    CHECK(Pull(d, "AMXX_L_Foot", Height(d, cs[foot]) + 1.f - Height(d, now[foot]), 0.8f));
    CHECK(!d.FreeSide(0, 0.8f) && d.FreeSide(0, 0.f));
    d.ComponentPose(0.f, now, false);
    CHECK(D(now[foot], start[foot]) < 0.1f);
    // half way from free to attached the leg keeps its lengths
    const PelvisRig r = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), d.BoneCount());
    BoardPose deck;
    d.BoardAt(0.f, deck);
    std::vector<FTr> half = start;
    BoardFeet f;
    f.placed[0] = true;
    f.on[0] = 0.5f;
    ApplyBoardFeet(half.data(), d.BoneCount(), r, f, &deck);
    CHECK_NEAR(D(half[r.thigh[0]], half[r.calf[0]]), D(start[r.thigh[0]], start[r.calf[0]]), 0.01);
    CHECK_NEAR(D(half[r.calf[0]], half[r.foot[0]]), D(start[r.calf[0]], start[r.foot[0]]), 0.01);
    CHECK_NEAR(D(half[r.foot[0]], half[r.toe[0]]), D(start[r.foot[0]], start[r.toe[0]]), 0.01);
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

// 2026-12-06 (owner: a re-attached foot came out deformed): attaching gives the game's foot on the deck, turned and
// slid to where the free foot was, not the free orientation laid onto the deck
TEST(step3b_a_twisted_free_foot_attaches_as_the_games_foot) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    const int foot = BoneNamed(d, "AMXX_L_Foot"), toe = BoneNamed(d, "AMXX_L_Toe0"), calf = BoneNamed(d, "AMXX_L_Calf");
    d.SetEditTime(0.f);
    std::vector<FTr> game, now;
    d.ComponentPose(0.f, game, false);
    d.SetFeetSnap(false, 0.f);
    d.SetPending(foot, QMul(d.Edited(foot, 0.f), QFromRotatorDeg(0, 0, 40)));   // the foot twisted on its ankle
    d.CommitKey(0.f);
    d.SetFeetSnap(true, 0.f);
    d.clip().boardFeet.placed[0] = false;   // 2026-12-07: ticked again, a keyed foot on the deck is attached; this test wants it free
    CHECK(d.FreeSide(0, 0.f));
    d.ComponentPose(0.f, now, false);
    CHECK(d.TryAttach(0, 0.f));
    CHECK(!d.FreeSide(0, 0.f) && d.BoardLeg(foot));
    std::vector<FTr> done;
    d.ComponentPose(0.f, done, false);
    CHECK(D(done[foot], now[foot]) < 3.5f);
    // the ankle joint as the game's, whatever turn about the deck's up the attach needed
    auto rel = [&](const std::vector<FTr>& x) { return QMul(QInv(TrQ(x[calf])), TrQ(x[foot])); };
    const float fromGame = 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(rel(done), rel(game))))) * 57.29578f;
    CHECK(fromGame < 20.f + std::fabs(d.FeetAt(0.f).turn[0]));
    CHECK_NEAR(D(done[foot], done[toe]), D(game[foot], game[toe]), 0.01);
    // (2026-12-08: a trick is not held: its leg keys at this time become the game's leg, they are not removed)
}

// 2026-12-06: with the pelvis moved, pulling a free knee started with a jump (the target was read on the shown leg, the
// turn applied to the leg without the pelvis offset)
TEST(step3b_free_knee_pulled_where_it_is_does_not_move) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    d.SetFeetSnap(false, 0.f);
    d.clip().pelvis.push_back(PosKey{0.f, {4.f, 3.f, -9.f}, true});
    const int knee = BoneNamed(d, "AMXX_L_Calf"), foot = BoneNamed(d, "AMXX_L_Foot");
    std::vector<FTr> a, b;
    d.ComponentPose(0.f, a, false);
    const float target[3] = {a[knee].px, a[knee].py, a[knee].pz};
    d.IkBegin(knee, 0.f);
    CHECK(d.IkMoveJoint(knee, target, true, true, 0.f));
    d.IkEnd();
    d.ComponentPose(0.f, b, false);
    CHECK(D(a[knee], b[knee]) < 0.5f && D(a[foot], b[foot]) < 0.5f);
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

TEST(snap_off_keeps_the_knee_under_a_moved_pelvis) {
    int completed = 0, withFeet = 0;   // completed: exact cases, all of them dragged and snapped back; withFeet: with board feet
    for (const bool hold : {true, false})
        for (const float knee : {-42.f, -20.f, 25.f}) for (const float down : {-8.f, -14.f, -20.f}) {
            EditorDoc d;
            CHECK(Open(d));
            if (!hold) d.SetHold(false, 0.f);
            d.clip().boardFeet.knee[0] = knee;
            d.clip().pelvis.push_back(PosKey{0.f, {5.f, 2.f, down}, true});
            d.clip().pelvisRot.push_back(PosKey{0.f, {3.75f, -0.8f, 23.f}, true});
            std::vector<FTr> before, after;
            d.ComponentPose(0.f, before, false);
            const bool exact = d.SetFeetSnap(false, 0.f);
            d.ComponentPose(0.f, after, false);
            std::printf("moved pelvis, knee %.0f hold %d: exact %d, %.3f cm %.2f deg\n", knee, (int)hold, (int)exact, LegGap(before, after), TurnGap(before, after), d.FeetAt(0.f).knee[0]);
            if (!exact) continue;
            CHECK(LegGap(before, after) < 0.2f);
            CHECK(TurnGap(before, after) < 1.f);
            completed++;   // 2026-12-08: since the knee side follows the leg's bend (SolveLeg), leg keys alone often do it
            // review 2026-12-08: the rest runs for leg keys alone too (it was skipped, and every case had leg keys only)
            std::string err;
            const std::string text = d.SaveText(err);
            Clip back;
            CHECK(ParseClip(text, "g", back, err) && !back.boardFeet.snap);
            if (HasBoardFeet(d.clip())) { withFeet++; CHECK(EvalBoardFeet(back, 0.f, true).Any()); }
            // the foot still goes where it is dragged
            const int foot = RIdx("AMXX_L_Foot");
            const float target[3] = {after[foot].px - 3.f, after[foot].py, after[foot].pz + 6.f};
            d.IkBegin(foot, 0.f);
            CHECK(d.IkMoveJoint(foot, target, false, true, 0.f));
            d.IkEnd();
            d.CommitKey(0.f);
            d.ComponentPose(0.f, after, false);
            CHECK(std::fabs(after[foot].px - target[0]) + std::fabs(after[foot].pz - target[2]) < 1.f);
            // switching the snap on again moves nothing and the leg stays free
            std::vector<FTr> now;
            d.SetFeetSnap(true, 0.f);
            d.ComponentPose(0.f, now, false);
            CHECK(LegGap(after, now) < 0.01f);
            if (hold) CHECK(!d.BoardLeg(foot));
        }
    std::printf("snap off under a moved pelvis: %d exact cases, %d with board feet\n", completed, withFeet);
    CHECK(completed > 0);
}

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

// 2026-12-07 (owner, Manual_RGS_regular_6): snap off then on kept the leg keys but no board setting, so in game the front
// foot was no longer held on the board. Ticked again, a keyed foot standing on the deck is attached ("on": true, every
// value zero: the mod only seats its sole where the keys put it); a foot lifted off the deck stays free
TEST(snap_on_again_attaches_the_keyed_feet_on_the_deck_only) {
    EditorDoc d;
    if (!OpenOnDeck(d)) return;
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    const int lf = BoneNamed(d, "AMXX_L_Foot"), rf = BoneNamed(d, "AMXX_R_Foot");
    BoardPose deck;
    CHECK(d.BoardAt(t, deck));
    float along[3] = {1.f, 0.f, 0.f};
    QRotVec(deck.q, along[0], along[1], along[2]);
    const float target[3] = {cs[lf].px + along[0] * 6.f, cs[lf].py + along[1] * 6.f, cs[lf].pz + along[2] * 6.f};
    CHECK(d.BoardFootTo(0, target, t));   // the left foot slid on the deck
    CHECK(d.SetFeetSnap(false, t));
    CHECK(Pull(d, "AMXX_R_Foot", 15.f, t));   // the right foot lifted off the deck by its leg keys
    std::vector<FTr> before, after;
    d.ComponentPose(t, before, false);
    CHECK(d.SetFeetSnap(true, t));
    d.ComponentPose(t, after, false);
    std::printf("snap on again: left attached %d, right attached %d, left foot moved %.2f cm, right %.2f cm\n",
                (int)d.clip().boardFeet.placed[0], (int)d.clip().boardFeet.placed[1], D(before[lf], after[lf]), D(before[rf], after[rf]));
    CHECK(d.clip().boardFeet.placed[0]);    // on the deck: held there in game
    CHECK(!d.clip().boardFeet.placed[1]);   // in the air: stays free
    CHECK(D(before[lf], after[lf]) < 3.5f && D(before[rf], after[rf]) < 0.01f);
    std::string err;
    const std::string text = d.SaveText(err);
    CHECK(text.find("\"on\": true") != std::string::npos);
    CHECK(d.Undo() && !d.clip().boardFeet.snap && !d.clip().boardFeet.placed[0]);   // one undo step
}
