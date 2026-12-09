// 2026-12-07 (step 6): the board-feet options for every kind of clip that stands on the board.
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace {
int RIdx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
std::string Skel() {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    return SkeletonToJson(s);
}
std::string Figure(const char* name, bool upsideDown) {
    FigureRec r; r.figure = name; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == RIdx("AMXX_L_Calf") || b == RIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
        BoardPose bp;
        bp.p[2] = 7.f;
        if (upsideDown) bp.q = Quat{1.f, 0.f, 0.f, 0.f};   // a half turn about the board's length: its up points down
        r.board.push_back(bp);
    }
    return FigureToJson(r);
}
bool Open(EditorDoc& d, uint32_t state, const char* trick, bool upsideDown = false) {
    std::string err;
    FigureVariant v; v.state = state; v.trick = trick;
    if (!d.LoadSkeleton(Skel(), err) || !d.LoadFigure(Figure("x_RGS_regular", upsideDown), v, err)) return false;
    d.NewClip(v);
    return true;
}
}   // namespace

TEST(every_kind_riding_clip_has_board_feet) {
    EditorDoc d;
    CHECK(Open(d, ST_Riding, ""));
    const int thigh = RIdx("AMXX_L_Thigh"), foot = RIdx("AMXX_L_Foot");
    CHECK(d.clip().boardFeet.snap && d.BoardFeetOn());
    CHECK(!d.IsEditable(thigh) && !d.IsEditable(foot));   // the feet stay on the board: the handles
    d.SetHold(true, 0.f);   // one pose: the settings are written as they are
    d.BoardFootTurnBy(0, 10.f, 0.f);
    CHECK_NEAR(d.FeetAt(0.f).turn[0], 10.0, 1e-4);
    std::string err;
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(!text.empty() && ParseClip(text, "r", back, err) && back.boardFeet.snap && back.boardFeet.turn[0] == 10.f);
    CHECK(text.find(R"("snap")") == std::string::npos);   // on is what a riding clip reads without it
    d.SetFeetSnap(false, 0.f);   // 2026-12-08 off: still moves from the game's foot (not seated), never free leg keys
    CHECK(d.BoardFeetOn() && d.FeetRiseMode() && !d.IsEditable(thigh) && !d.IsEditable(foot));
    CHECK(d.FeetAt(0.f).turn[0] == 10.f);
    d.SetFeetSnap(true, 0.f);
    CHECK(d.BoardFeetOn() && !d.IsEditable(thigh));
}

// 2026-12-09 (owner): a trick's feet follow the game too: the board handles, never leg keys, whatever "snap" says
TEST(every_kind_trick_feet_follow_the_game) {
    EditorDoc d;
    CHECK(Open(d, ST_Trick, "Kickflip"));
    const int thigh = RIdx("AMXX_L_Thigh");
    CHECK(!d.clip().boardFeet.snap && d.BoardFeetOn() && d.FeetRiseMode() && !d.FreeFeet() && !d.LegKeysFree());
    CHECK(!d.IsEditable(thigh) && d.BoardLeg(thigh));
    std::string err;
    d.clip().pelvis.push_back(PosKey{0.f, {0.f, 0.f, -3.f}, true});   // something to save
    CHECK(d.SaveText(err).find("boardFeet") == std::string::npos);   // nothing written for the default
    d.BoardFootTurnBy(0, 10.f, 0.f);
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(ParseClip(text, "t", back, err) && EvalBoardFeet(back, 0.f, false).autoSeat);   // the mod seats it by itself
    EditorDoc landing;   // 2026-12-10 (owner): landings too, no leg keys any more
    CHECK(Open(landing, ST_Landing, "Kickflip"));
    CHECK(landing.BoardFeetOn() && !landing.IsEditable(thigh) && !landing.LegKeysFree() && landing.BoardLeg(thigh));
}

TEST(every_kind_old_trick_clip_with_leg_keys_plays_and_converts) {
    EditorDoc d;
    CHECK(Open(d, ST_Trick, "Kickflip"));
    std::string err;
    const char* old = R"({"format":"sanim","version":1,"name":"o","trigger":{"states":["Trick"],"trick":"Kickflip"},"play":{"duration":1},"tracks":{"AMXX_L_Thigh":[{"t":0,"q":[0,0,0.1,1]},{"t":0.5,"q":[0,0,0.2,1]}]}})";
    CHECK(d.OpenClip(old, "o.sanim", err));
    CHECK(d.OldLegKeys() && !d.IsEditable(RIdx("AMXX_L_Thigh")));   // the Feet card offers "Convert to foot moves"
    CHECK(d.SaveText(err).find("boardFeet") == std::string::npos);   // saved without the new setting, as before
    // 2026-12-10: its leg track is locked (never written by Studio): made shorter, the clip still saves and reads back,
    // the leg keys as they were
    float lastKey = 0.f;   // as the length control: never under the last key (locked leg keys included)
    for (float k : d.KeyTimes(-1)) lastKey = std::fmax(lastKey, k);
    CHECK(lastKey > 0.49f);
    d.SetDuration(std::fmax(0.6f, lastKey));
    const std::string shorter = d.SaveText(err);
    Clip back;
    CHECK(!shorter.empty() && ParseClip(shorter, "o.sanim", back, err));
    bool legKept = false;
    for (const Track& tr : back.tracks) legKept = legKept || (tr.bone == "AMXX_L_Thigh" && tr.keys.size() == 2);
    CHECK(legKept && d.OldLegKeys());
}

TEST(every_kind_riding_clip_with_leg_keys_stays_locked) {   // an older manual / riding clip: its leg tracks are kept, not edited
    EditorDoc d;
    CHECK(Open(d, ST_Riding, ""));
    std::string err;
    const char* old = R"({"format":"sanim","version":1,"name":"o","trigger":{"states":["Riding"]},"play":{"duration":1},"tracks":{"AMXX_L_Thigh":[{"t":0,"q":[0,0,0.1,1]}],"AMXX_Head":[{"t":0,"q":[0,0,0,1]}]}})";
    CHECK(d.OpenClip(old, "o.sanim", err));
    CHECK(d.clip().boardFeet.snap && d.HasLockedTracks() && !d.IsEditable(RIdx("AMXX_L_Thigh")));
}

TEST(every_kind_deck_upside_down_is_not_followed_out_of_a_grind) {
    EditorDoc t;
    CHECK(Open(t, ST_Trick, "Kickflip", true));
    t.SetFeetSnap(true, 0.f);
    BoardPose deck;
    CHECK(t.DeckFor(0.f, deck));
    float up[3] = {0.f, 0.f, 1.f};
    QRotVec(deck.q, up[0], up[1], up[2]);
    CHECK(up[2] > 0.99f && std::fabs(deck.p[2] - 7.f) < 1e-3f);   // straight up, where the board is
    EditorDoc g;
    CHECK(Open(g, ST_Grind, "BS_Smith", true));
    BoardPose gd;
    CHECK(g.DeckFor(0.f, gd));
    float gu[3] = {0.f, 0.f, 1.f};
    QRotVec(gd.q, gu[0], gu[1], gu[2]);
    CHECK(gu[2] < -0.99f);   // a grind: the deck as it is
    EditorDoc land;   // 2026-12-10: a landing's feet follow the game too: always a deck
    CHECK(Open(land, ST_Landing, "Kickflip", true));
    BoardPose ld;
    CHECK(land.DeckFor(0.f, ld));
}

// 2026-12-09 (owner: a new Ollie with only foot moves could not be saved, "the clip has no key")
TEST(every_kind_trick_with_only_foot_moves_saves) {
    EditorDoc d;
    CHECK(Open(d, ST_Trick, "Ollie"));
    CHECK(!d.IsHold());
    const float t = 0.3f;
    d.SetEditTime(t);
    d.Checkpoint("foot turn");
    d.BoardFootTurnBy(0, 15.f, t);
    std::printf("trick foot move: feet keys %d / %d, constants %d, tracks %d\n", (int)d.clip().feetA[0].size(), (int)d.clip().feetA[1].size(),
                (int)d.clip().boardFeet.Any(), (int)d.clip().tracks.size());
    CHECK(HasBoardFeet(d.clip()));
    std::string err;
    const std::string text = d.SaveText(err);
    if (text.empty()) std::printf("save refused: %s\n", err.c_str());
    CHECK(!text.empty());
}
