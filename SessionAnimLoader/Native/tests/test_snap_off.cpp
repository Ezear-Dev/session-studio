// 2026-12-05 (owner): "Feet snap the board" off on a grind clip: the legs are posed freely (IK, keys), like other bones.
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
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

TEST(snap_back_on_gives_the_games_feet) {
    EditorDoc d;
    CHECK(Open(d));
    std::vector<FTr> game, now;
    d.ComponentPose(0.f, game, false);
    d.SetFeetSnap(false, 0.f);
    d.SetPending(RIdx("AMXX_L_Thigh"), QFromRotatorDeg(0, 30, 0));
    d.CommitKey(0.f);
    d.SetFeetSnap(true, 0.f);
    CHECK(d.BoardFeetOn() && d.clip().tracks.empty());
    d.ComponentPose(0.f, now, false);
    CHECK(LegGap(game, now) < 0.01f);
    CHECK(d.Undo());
    CHECK(d.clip().tracks.size() == 1 && !d.clip().boardFeet.snap);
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
