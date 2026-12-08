// 2026-12-08 (owner: "never stop the game from holding the feet on the board; let its physics live, and let us move the
// feet, on the board or not"): on the board (not a trick or a landing) a foot is only ever moved FROM the game's own foot.
// "Feet snap the board" off keeps those moves (not seated on the deck) and adds a rise; old leg keys can be converted.
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/player.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include "../../../SessionStudio/model/ik.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {
int FIdx(const char* n) { auto v = RefNames(); for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float Dist(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
std::vector<FTr> Bent() {   // reference skeleton, both knees bent 40 degrees
    const auto par = RefParents();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    std::vector<Quat> lq(n, QIdent);
    lq[FIdx("AMXX_L_Calf")] = QFromRotatorDeg(0, 40, 0);
    lq[FIdx("AMXX_R_Calf")] = QFromRotatorDeg(0, 40, 0);
    std::unique_ptr<bool[]> dd(new bool[n]);
    for (int i = 0; i < n; i++) dd[i] = true;
    std::vector<FTr> cs(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    ToComponent(cs.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    return cs;
}
// the whole skater moved and turned (as the game moves it with the board)
void Rigid(std::vector<FTr>& cs, Quat q, const float t[3]) {
    for (FTr& b : cs) {
        float p[3] = {b.px, b.py, b.pz};
        QRotVec(q, p[0], p[1], p[2]);
        b.px = p[0] + t[0]; b.py = p[1] + t[1]; b.pz = p[2] + t[2];
        const Quat r = QNorm(QMul(q, TrQ(b)));
        b.qx = r.x; b.qy = r.y; b.qz = r.z; b.qw = r.w;
    }
}
std::string Skel() {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    return SkeletonToJson(s);
}
std::string Fig(float deckZ = 7.f) {   // deckZ far below: the feet are in the air
    FigureRec r; r.figure = "Manual_RGS_regular"; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == FIdx("AMXX_L_Calf") || b == FIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
        BoardPose bp;
        bp.p[2] = deckZ;
        r.board.push_back(bp);
    }
    return FigureToJson(r);
}
bool OpenManual(EditorDoc& d, float deckZ = 7.f) {
    std::string err;
    FigureVariant v; v.state = ST_Manual;
    if (!d.LoadSkeleton(Skel(), err) || !d.LoadFigure(Fig(deckZ), v, err)) return false;
    d.NewClip(v);
    return true;
}
void Add(EditorDoc& d, const char* bone, Quat q) {
    Track tr;
    tr.bone = bone;
    tr.index = FIdx(bone);
    tr.keys.push_back(Key{0.f, q, true});
    d.clip().tracks.push_back(tr);
}
}   // namespace

TEST(feet_rise_moves_the_foot_along_its_sole_normal_without_a_deck_only) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = Bent();
    const int lf = rig.foot[0];
    float ax[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(base[lf]), ax[0], ax[1], ax[2]);
    BoardFeet f;
    f.rise[0] = 8.f;
    CHECK(f.Side(0) && !f.Side(1));
    std::vector<FTr> cs = base;
    CHECK(ApplyBoardFeet(cs.data(), n, rig, f));
    const float d[3] = {cs[lf].px - base[lf].px, cs[lf].py - base[lf].py, cs[lf].pz - base[lf].pz};
    std::printf("rise 8 cm: ankle moved %.2f cm, %.2f along the foot's X\n", std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2]);
    CHECK_NEAR(std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), 8.0, 0.1);
    CHECK_NEAR(std::fabs(d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2]), 8.0, 0.3);
    const Quat dq = QMul(QInv(TrQ(base[lf])), TrQ(cs[lf]));
    CHECK(std::fabs(dq.w) > 0.9999f);   // the sole keeps its tilt
    // with a deck (snap on) the sole is seated: the rise is not used
    BoardPose deck;
    deck.p[0] = base[lf].px; deck.p[1] = base[lf].py; deck.p[2] = base[lf].pz - 10.f;
    std::vector<FTr> a = base, b = base;
    BoardFeet g = f;
    g.rise[0] = 0.f;
    g.placed[0] = true;
    ApplyBoardFeet(a.data(), n, rig, f, &deck);
    ApplyBoardFeet(b.data(), n, rig, g, &deck);
    CHECK(Dist(a[lf], b[lf]) < 1e-3f);
}

// the complaint itself: the feet must follow the game's feet (so the board). Moving and turning the whole skater before the
// moves gives the same result as moving it after them, with every value used
TEST(feet_moves_follow_the_games_feet) {
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    BoardFeet f;
    f.knee[0] = 15.f; f.slide[0][0] = 4.f; f.slide[0][1] = -3.f; f.turn[0] = 20.f; f.lift[0] = 12.f; f.roll[0] = 4.f; f.rise[0] = 6.f;
    f.knee[1] = -10.f; f.slide[1][1] = 5.f; f.lift[1] = -15.f; f.rise[1] = 10.f;
    const float axis[3] = {0.3f, 0.8f, 0.52f};
    const float move[3] = {35.f, -12.f, 20.f};
    float worst = 0.f;
    for (const float deg : {25.f, -60.f, 140.f}) {
        const float l = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]), h = deg * 0.0087266f, s = std::sin(h) / l;
        const Quat q = QNorm(Quat{axis[0] * s, axis[1] * s, axis[2] * s, std::cos(h)});
        std::vector<FTr> a = Bent(), b = Bent();
        CHECK(ApplyBoardFeet(a.data(), n, rig, f));
        Rigid(a, q, move);   // moved after
        Rigid(b, q, move);   // moved before
        CHECK(ApplyBoardFeet(b.data(), n, rig, f));
        for (int i = 0; i < n; i++) if (rig.footSide[i] >= 0 || i == rig.calf[0] || i == rig.calf[1]) worst = std::fmax(worst, Dist(a[i], b[i]));
    }
    std::printf("feet follow the game's feet: worst %.4f cm\n", worst);
    CHECK(worst < 0.05f);
}

TEST(feet_rise_round_trips_and_older_files_read_zero) {
    Clip c;
    std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"r","trigger":{"states":["Manual"]},"play":{"duration":1},"tracks":{},"boardFeet":{"snap":false,"left":{"rise":7.5},"right":{"keys":[{"t":0,"knee":0,"interp":"linear"},{"t":1,"knee":0,"rise":12,"interp":"linear"}]}}})", "r", c, err));
    CHECK(c.boardFeet.rise[0] == 7.5f && !c.boardFeet.snap);
    CHECK_NEAR(EvalBoardFeet(c, 0.5f, false).rise[1], 6.0, 1e-4);
    const std::string js = ClipToJson(c);
    Clip back;
    CHECK(ParseClip(js, "r", back, err) && ClipToJson(back) == js);
    CHECK(back.boardFeet.rise[0] == 7.5f && EvalBoardFeet(back, 1.f, false).rise[1] == 12.f);
    Clip old;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"o","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"knee":5}}})", "o", old, err));
    CHECK(old.boardFeet.rise[0] == 0.f && ClipToJson(old).find("rise") == std::string::npos);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"x","trigger":{"states":["Manual"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"rise":60}}})", "x", old, err));
}

TEST(feet_on_a_manual_keep_the_handles_and_make_no_leg_key) {
    EditorDoc d;
    CHECK(OpenManual(d));
    CHECK(FeetFollowGame(d.clip().states) && d.BoardFeetOn() && d.FeetRiseMode());   // 2026-12-08: automatic seating
    const float t = d.HeldViewTime();
    d.BoardFootTurnBy(0, 12.f, t);
    CHECK(d.SetFeetSnap(false, t));
    CHECK(d.BoardFeetOn() && d.FeetRiseMode() && !d.FreeFeet());
    CHECK(d.clip().tracks.empty() && d.FeetAt(t).turn[0] == 12.f);
    for (const char* b : {"AMXX_L_Thigh", "AMXX_L_Calf", "AMXX_L_Foot"}) CHECK(!d.IsEditable(FIdx(b)) && d.BoardLeg(FIdx(b)));
    CHECK(d.Undo() && d.clip().boardFeet.snap);
}

TEST(feet_rise_handle_and_heel_ring_sign) {
    EditorDoc d;
    {   // the owner's Manual recording, with its real deck (skipped on another machine)
        const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
        auto read = [](const std::string& path, std::string& out) {
            FILE* fp = std::fopen(path.c_str(), "rb");
            if (!fp) return false;
            out.clear();
            char buf[65536];
            for (size_t k; (k = std::fread(buf, 1, sizeof(buf), fp)) > 0;) out.append(buf, k);
            std::fclose(fp);
            return true;
        };
        std::string skel, fig, err;
        FigureVariant v; v.state = ST_Manual;
        if (!read(dir + "_skeleton.json", skel) || !read(dir + "_figures/" + FigureKey(v) + ".json", fig)) return;
        if (!d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return;
        d.NewClip(v);
    }
    const float t = d.HeldViewTime();
    auto FIdx = [&](const char* nm) { const auto& names = d.skeleton().names; for (int i = 0; i < (int)names.size(); i++) if (names[i] == nm) return i; return -1; };
    const int lf = FIdx("AMXX_L_Foot"), toe = FIdx("AMXX_L_Toe0");
    std::vector<FTr> a, b;
    d.ComponentPose(t, a, false);
    // the handle is dragged 8 cm along the sole's normal (in this synthetic pose the foot's X is not the world's up)
    float ax[3] = {1.f, 0.f, 0.f};
    QRotVec(TrQ(a[lf]), ax[0], ax[1], ax[2]);
    const float target[3] = {a[lf].px + ax[0] * 8.f, a[lf].py + ax[1] * 8.f, a[lf].pz + ax[2] * 8.f};
    CHECK(d.BoardFootRiseTo(0, target, t));
    d.ComponentPose(t, b, false);
    std::printf("rise handle: rise %.1f cm, ankle moved %.2f cm\n", d.FeetAt(t).rise[0], Dist(a[lf], b[lf]));
    CHECK(d.FeetAt(t).rise[0] > 5.f);   // the seated foot comes off on the way
    CHECK_NEAR(Dist(a[lf], b[lf]), 8.0, 0.5);
    {   // well up in the air for the ring
        float up[3] = {b[lf].px + ax[0] * 12.f, b[lf].py + ax[1] * 12.f, b[lf].pz + ax[2] * 12.f};
        CHECK(d.BoardFootRiseTo(0, up, t));
    }
    // the stage's third ring: a turn about rax x tax that takes the toes up is a toe lift (the stage writes -pitch)
    float tax[3], rax[3];
    CHECK(d.BoardFootTurnAxis(0, t, tax) && d.BoardFootRollAxis(0, t, rax));
    const float pax[3] = {rax[1] * tax[2] - rax[2] * tax[1], rax[2] * tax[0] - rax[0] * tax[2], rax[0] * tax[1] - rax[1] * tax[0]};
    d.ComponentPose(t, a, false);
    d.BoardFootLiftBy(0, 15.f, t);   // heel up
    d.ComponentPose(t, b, false);
    const float v0[3] = {a[toe].px - a[lf].px, a[toe].py - a[lf].py, a[toe].pz - a[lf].pz};
    const float v1[3] = {b[toe].px - b[lf].px, b[toe].py - b[lf].py, b[toe].pz - b[lf].pz};
    const float pitch = TwistAboutDeg(ShortestArc(v0, v1), pax);
    std::printf("heel up 15 deg in the air: pitch about the ring's Y %.1f deg\n", pitch);
    CHECK(pitch < -5.f);   // the sign the stage relies on (the ring axis is not exactly the turn axis)
}

TEST(feet_old_leg_keys_convert_to_moves_from_the_games_foot) {
    for (const bool snap : {false, true}) {
        EditorDoc d;
        CHECK(OpenManual(d));
        const float t = d.HeldViewTime();
        if (!snap) CHECK(d.SetFeetSnap(false, t));
        Add(d, "AMXX_L_Thigh", QFromRotatorDeg(0, -15, 8));
        Add(d, "AMXX_L_Calf", QFromRotatorDeg(0, 12, 0));
        Add(d, "AMXX_Head", QFromRotatorDeg(0, 10, 0));
        CHECK(d.OldLegKeys() && !d.FreeSide(0, t) && !d.IsEditable(FIdx("AMXX_L_Thigh")));
        const int lf = FIdx("AMXX_L_Foot");
        std::vector<FTr> a, b;
        d.ComponentPose(t, a, false);
        float worst = -1.f;
        CHECK(d.ConvertLegKeys(t, &worst));
        d.ComponentPose(t, b, false);
        bool legKeys = false, head = false;
        for (const Track& tr : d.clip().tracks) { legKeys = legKeys || IsLegBone(tr.bone); head = head || tr.bone == "AMXX_Head"; }
        std::printf("convert (snap %d): ankle %.2f cm from the keyed one (worst %.2f), turn %.0f lift %.0f rise %.1f knee %.0f\n", (int)snap,
                    Dist(a[lf], b[lf]), worst, d.FeetAt(t).turn[0], d.FeetAt(t).lift[0], d.FeetAt(t).rise[0], d.FeetAt(t).knee[0]);
        CHECK(!legKeys && head && !d.OldLegKeys() && d.clip().boardFeet.Side(0));
        if (!snap) CHECK(Dist(a[lf], b[lf]) < 1.f);   // not seated: the same place
        CHECK(d.Undo() && d.OldLegKeys());
    }
}

// the owner's installed clips that still pose legs by keys on the board: each converted on its recording (nothing written)
TEST(feet_convert_the_installed_clips_with_leg_keys) {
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
    HANDLE h = FindFirstFileA((dir + "*.sanim").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int seen = 0;
    do {
        std::string text, fig;
        EditorDoc d;
        if (!read(dir + fd.cFileName, text) || !d.LoadSkeleton(skel, err) || !d.OpenClip(text, fd.cFileName, err)) continue;
        if (!FeetFollowGame(d.clip().states)) continue;
        const FigureVariant v = VariantOfClip(d.clip());
        if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, fd.cFileName, err)) continue;
        if (!d.OldLegKeys()) continue;
        float worst = -1.f, turned = -1.f;
        const float t = d.IsHold() ? d.HeldViewTime() : 0.f;
        CHECK(d.ConvertLegKeys(t, &worst, &turned));
        CHECK(!d.OldLegKeys());
        std::printf("convert %s (snap %d): worst ankle miss %.2f cm, foot turned %.1f deg\n", fd.cFileName, (int)d.clip().boardFeet.snap, worst, turned);
        seen++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::printf("convert: %d installed clips with leg keys on the board\n", seen);
}

// 2026-12-08 (owner: with the snap off the foot could no longer be turned on its length): a foot not seated rolls up to
// 90 degrees; a seated one keeps 8
TEST(feet_not_seated_roll_far) {
    EditorDoc d;
    CHECK(OpenManual(d, -300.f));   // in the air
    const float t = d.HeldViewTime();
    d.BoardFootRollBy(0, 48.f, t);
    CHECK(d.FeetAt(t).roll[0] == 48.f);
    const int lf = FIdx("AMXX_L_Foot");
    std::vector<FTr> a, b;
    BoardFeet f = d.FeetAt(t);
    d.ComponentPose(t, a, false);
    d.BoardFootRollBy(0, -48.f, t);
    d.ComponentPose(t, b, false);
    const float turned = 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(TrQ(a[lf]), TrQ(b[lf]))))) * 57.29578f;
    std::printf("roll 48 deg not seated: the foot turned %.1f deg\n", turned);
    CHECK(turned > 40.f);
    std::string err;
    d.BoardFootRollBy(0, 48.f, t);   // something to save
    const std::string text = d.SaveText(err);
    Clip back;
    CHECK(ParseClip(text, "r", back, err) && back.boardFeet.roll[0] == 48.f);
    Clip bad;
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"x","trigger":{"states":["Manual"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"roll":100}}})", "x", bad, err));
    (void)f;
}

// 2026-12-08 (owner): each foot is seated by itself when its sole is near the deck; in the air its toes never bend
namespace {
// the owner's Manual recording at the middle of the move, with its real deck (skipped on another machine)
struct AutoSetup {
    bool ok = false;
    std::vector<FTr> base;
    PelvisRig rig;
    int n = 0;
    BoardPose deck;
    // the real deck moved along its up so that its surface is "over" cm under foot s's sole
    BoardPose DeckUnder(int s, float over) const {
        BoardPose b = deck;
        float up[3] = {0.f, 0.f, 1.f};
        QRotVec(b.q, up[0], up[1], up[2]);
        const float d = SoleGapOverDeck(base.data(), rig, s, b) - over;
        for (int k = 0; k < 3; k++) b.p[k] += up[k] * d;
        return b;
    }
};
AutoSetup MakeAuto() {
    AutoSetup a;
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    auto read = [](const std::string& path, std::string& out) {
        FILE* fp = std::fopen(path.c_str(), "rb");
        if (!fp) return false;
        out.clear();
        char buf[65536];
        for (size_t k; (k = std::fread(buf, 1, sizeof(buf), fp)) > 0;) out.append(buf, k);
        std::fclose(fp);
        return true;
    };
    std::string skel, fig, err;
    FigureVariant v; v.state = ST_Manual;
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "_figures/" + FigureKey(v) + ".json", fig)) return a;
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return a;
    d.NewClip(v);
    const float t = d.HeldViewTime();
    d.ComponentPose(t, a.base, false);   // the game's pose, no foot moved
    if (!d.BoardAt(t, a.deck)) return a;
    const auto& sk = d.skeleton();
    a.n = (int)sk.names.size();
    a.rig = BuildPelvisRig(sk.names, sk.parents.data(), a.n);
    a.ok = a.rig.Ok() && (int)a.base.size() == a.n;
    return a;
}
float ToeBend(const std::vector<FTr>& cs, const PelvisRig& r, int s) {
    const Quat l = QNorm(QMul(QInv(TrQ(cs[r.foot[s]])), TrQ(cs[r.toe[s]])));
    return 2.f * std::acos(std::fmin(1.f, std::fabs(l.w))) * 57.29578f;
}
}   // namespace

TEST(feet_auto_seat_near_the_deck_free_above_it) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    BoardFeet f;
    f.autoSeat = true;
    f.slide[0][0] = 3.f;   // something to do on the left foot
    for (const float over : {0.5f, 10.f}) {
        const BoardPose deck = a.DeckUnder(0, over);
        std::vector<FTr> autoPose = a.base, seated = a.base, air = a.base;
        CHECK(ApplyBoardFeet(autoPose.data(), a.n, a.rig, f, &deck));
        BoardFeet plain = f;
        plain.autoSeat = false;
        ApplyBoardFeet(seated.data(), a.n, a.rig, plain, &deck);   // the snap as before
        ApplyBoardFeet(air.data(), a.n, a.rig, plain, nullptr);    // no deck
        const int lf = a.rig.foot[0];
        std::printf("auto seat, sole %.1f cm over the deck: %.3f cm from seated, %.3f cm from free\n", over, Dist(autoPose[lf], seated[lf]), Dist(autoPose[lf], air[lf]));
        if (over < 1.f) CHECK(Dist(autoPose[lf], seated[lf]) < 0.01f);
        else CHECK(Dist(autoPose[lf], air[lf]) < 0.01f);
    }
    CHECK(SeatWeight(1.f) == 1.f && SeatWeight(6.f) == 0.f && SeatWeight(3.5f) > 0.f && SeatWeight(3.5f) < 1.f);
}

TEST(feet_auto_seat_one_foot_up_one_on_the_deck) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    BoardFeet f;
    f.autoSeat = true;
    f.rise[0] = 15.f;    // the left foot raised off the deck
    f.placed[1] = true;  // the right one stays on it
    const BoardPose deck = a.DeckUnder(0, 0.f);
    std::vector<FTr> cs = a.base;
    CHECK(ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck));
    const float gl = SoleGapOverDeck(cs.data(), a.rig, 0, deck), gr = SoleGapOverDeck(cs.data(), a.rig, 1, deck);
    std::printf("one foot up: left sole %.1f cm over the deck, right %.2f cm\n", gl, gr);
    CHECK(gl > 10.f && std::fabs(gr) < 1.5f);
}

TEST(feet_toes_bend_only_on_the_deck) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const float bend0 = ToeBend(a.base, a.rig, 0);
    BoardFeet f;
    f.autoSeat = true;
    f.lift[0] = 30.f;   // heel up
    std::vector<FTr> on = a.base, up = a.base;
    const BoardPose nearDeck = a.DeckUnder(0, 0.f), farDeck = a.DeckUnder(0, 40.f);
    ApplyBoardFeet(on.data(), a.n, a.rig, f, &nearDeck);
    ApplyBoardFeet(up.data(), a.n, a.rig, f, &farDeck);
    const float bOn = ToeBend(on, a.rig, 0) - bend0, bUp = ToeBend(up, a.rig, 0) - bend0;
    std::printf("heel up 30 deg: toes bend %.1f deg on the deck, %.2f deg in the air\n", bOn, bUp);
    CHECK(std::fabs(bOn) > 5.f);
    CHECK(std::fabs(bUp) < 0.01f);
}

// 2026-12-08 (owner: "the passage from the deck to the air must be smooth"; the leg jumped and left the pull line): a foot
// raised 0 -> 15 cm in steps of 2.5 mm goes up along the deck's up, never back, with no jump and no sideways run
TEST(feet_auto_seat_rise_is_smooth) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const BoardPose deck = a.DeckUnder(0, 0.f);
    float up[3] = {0.f, 0.f, 1.f};
    QRotVec(deck.q, up[0], up[1], up[2]);
    const int lf = a.rig.foot[0];
    std::vector<FTr> prev;
    float h0 = 0.f, hPrev = 0.f, worstStep = 0.f, worstTurn = 0.f, worstSide = 0.f, P0[3] = {};
    bool back = false;
    for (int i = 0; i <= 60; i++) {
        BoardFeet f;
        f.autoSeat = true;
        f.placed[0] = true;   // a foot the user has touched (Studio stores it placed)
        f.rise[0] = 0.25f * i;
        std::vector<FTr> cs = a.base;
        ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck);
        const float P[3] = {cs[lf].px, cs[lf].py, cs[lf].pz};
        const float h = P[0] * up[0] + P[1] * up[1] + P[2] * up[2];
        if (i == 0) { h0 = h; for (int k = 0; k < 3; k++) P0[k] = P[k]; }
        else {
            back = back || h < hPrev - 1e-3f;
            worstStep = std::fmax(worstStep, Dist(cs[lf], prev[lf]));
            const float turned = 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(TrQ(cs[lf]), TrQ(prev[lf]))))) * 57.29578f;
            worstTurn = std::fmax(worstTurn, turned);
            float d[3] = {P[0] - P0[0], P[1] - P0[1], P[2] - P0[2]};
            const float du = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
            for (int k = 0; k < 3; k++) d[k] -= du * up[k];
            worstSide = std::fmax(worstSide, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
        }
        hPrev = h;
        prev = cs;
    }
    std::printf("rise 0-15 cm by 2.5 mm: ankle up %.2f cm, worst step %.3f cm, worst turn %.2f deg, sideways %.2f cm, back %d\n",
                hPrev - h0, worstStep, worstTurn, worstSide, (int)back);
    CHECK(!back);
    CHECK_NEAR(hPrev - h0, 15.0, 0.5);   // the ankle goes up as the rise
    CHECK(worstStep < 0.5f);             // no jump (a step is 0.25 cm)
    CHECK(worstTurn < 2.f);
    CHECK(worstSide < 1.f);
}

// 2026-12-08 (owner: on the heel ring the foot jumped off the board): a heel / toe lift, a roll or a turn of a seated foot
// keeps it seated (they pivot on the sole: the seating is measured without them)
TEST(feet_auto_seat_lift_roll_keep_the_foot_seated) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const int lf = a.rig.foot[0];
    float worst = 0.f;
    for (const float over : {0.f, 1.5f}) {
        const BoardPose deck = a.DeckUnder(0, over);
        for (const float lift : {-25.f, -10.f, 15.f, 40.f, 60.f})
            for (const float roll : {-8.f, 0.f, 8.f}) {
                BoardFeet f;
                f.autoSeat = true;
                f.lift[0] = lift; f.roll[0] = roll; f.turn[0] = 20.f;
                std::vector<FTr> autoPose = a.base, seated = a.base;
                ApplyBoardFeet(autoPose.data(), a.n, a.rig, f, &deck);
                BoardFeet plain = f;
                plain.autoSeat = false;
                ApplyBoardFeet(seated.data(), a.n, a.rig, plain, &deck);
                worst = std::fmax(worst, Dist(autoPose[lf], seated[lf]));
            }
    }
    std::printf("lift / roll / turn on a seated foot: worst %.4f cm from the snap\n", worst);
    CHECK(worst < 0.01f);
}


// review 2026-12-08: a foot the game holds on the deck, raised well off it, rolls far and lifts its heel about the ankle
// (the air's own moves), while its height comes from the seated pose
TEST(feet_auto_seat_raised_foot_moves_as_in_the_air) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const BoardPose deck = a.DeckUnder(0, 0.f);
    const int lf = a.rig.foot[0], toe = a.rig.toe[0];
    auto pose = [&](float lift, float roll) {
        BoardFeet f;
        f.autoSeat = true;
        f.placed[0] = true;
        f.rise[0] = 15.f;
        f.lift[0] = lift; f.roll[0] = roll;
        std::vector<FTr> cs = a.base;
        ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck);
        return cs;
    };
    const std::vector<FTr> p0 = pose(0.f, 0.f), pr = pose(0.f, 40.f), pl = pose(30.f, 0.f);
    const float rolled = 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(TrQ(p0[lf]), TrQ(pr[lf]))))) * 57.29578f;
    const float v0[3] = {p0[toe].px - p0[lf].px, p0[toe].py - p0[lf].py, p0[toe].pz - p0[lf].pz};
    const float v1[3] = {pl[toe].px - pl[lf].px, pl[toe].py - pl[lf].py, pl[toe].pz - pl[lf].pz};
    const float pitched = std::acos(std::fmax(-1.f, std::fmin(1.f, (v0[0] * v1[0] + v0[1] * v1[1] + v0[2] * v1[2]) /
                          std::sqrt((v0[0] * v0[0] + v0[1] * v0[1] + v0[2] * v0[2]) * (v1[0] * v1[0] + v1[1] * v1[1] + v1[2] * v1[2]))))) * 57.29578f;
    std::printf("raised 15 cm: roll 40 turns the foot %.1f deg; heel 30: ankle moves %.2f cm, shoe pitches %.1f deg, toes bend %.2f deg\n",
                rolled, Dist(p0[lf], pl[lf]), pitched, ToeBend(pl, a.rig, 0) - ToeBend(p0, a.rig, 0));
    CHECK(rolled > 35.f);
    CHECK(Dist(p0[lf], pl[lf]) < 0.3f);   // about the ankle
    CHECK(pitched > 25.f);
    CHECK(std::fabs(ToeBend(pl, a.rig, 0) - ToeBend(p0, a.rig, 0)) < 0.5f);
}

// review 2026-12-08: a foot slid off the deck's side or end leaves it without a jump
TEST(feet_auto_seat_slide_off_the_deck_is_smooth) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const BoardPose deck = a.DeckUnder(0, 0.f);
    const int lf = a.rig.foot[0];
    for (int axis = 0; axis < 2; axis++)
        for (const float sign : {-1.f, 1.f}) {
            std::vector<FTr> prev;
            float worst = 0.f, at = 0.f;
            for (int i = 0; i <= 60; i++) {
                BoardFeet f;
                f.autoSeat = true;
                f.placed[0] = true;
                f.slide[0][axis] = sign * 0.5f * i;
                std::vector<FTr> cs = a.base;
                ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck);
                if (i > 0 && Dist(cs[lf], prev[lf]) > worst) { worst = Dist(cs[lf], prev[lf]); at = 0.5f * i; }
                prev = cs;
            }
            std::printf("slide %c%d 0-30 cm by 0.5: worst ankle step %.2f cm at %.1f cm\n", sign > 0 ? '+' : '-', axis, worst, at);
            CHECK(worst < 1.5f);
        }
}

// 2026-12-08 (owner, Manual_RGS_regular_2 in game: knee -35, the jeans twisted over the shoe, the heel collar out behind
// the shin; measured 23 deg of ankle twist): turning the knee no longer twists the foot against the shin (the knee takes
// it), and the knee still goes where it was asked
TEST(feet_knee_turn_does_not_twist_the_ankle) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const BoardPose deck = a.DeckUnder(0, 0.f);
    const int c = a.rig.calf[0], ft = a.rig.foot[0];
    auto pose = [&](float knee) {
        BoardFeet f; f.autoSeat = true; f.placed[0] = true; f.knee[0] = knee; f.slide[0][0] = 19.6f; f.slide[0][1] = -2.4f;
        std::vector<FTr> cs = a.base;
        ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck);
        return cs;
    };
    const std::vector<FTr> p0 = pose(0.f);
    float worst = 0.f, moved = 0.f;
    for (const float kn : {-60.f, -35.f, -10.f, 20.f, 60.f}) {
        const std::vector<FTr> p = pose(kn);
        const Quat l0 = QMul(QInv(TrQ(p0[c])), TrQ(p0[ft])), l1 = QMul(QInv(TrQ(p[c])), TrQ(p[ft]));
        float ax[3] = {p[ft].px - p[c].px, p[ft].py - p[c].py, p[ft].pz - p[c].pz};
        QRotVec(QInv(TrQ(p[c])), ax[0], ax[1], ax[2]);
        const float l = std::sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        for (float& v : ax) v /= l;
        worst = std::fmax(worst, std::fabs(TwistAboutDeg(QNorm(QMul(l1, QInv(l0))), ax)));
        if (kn == -35.f) moved = Dist(p[c], p0[c]);
    }
    std::printf("knee turn -60..60: ankle twist against the shin at most %.2f deg; knee -35 moves the knee %.1f cm\n", worst, moved);
    CHECK(worst < 1.f);
    CHECK(moved > 5.f);
}

// 2026-12-08 (owner: the shin / ankle deformed in game on every clip with feet on the board, never on flip tricks, whose
// legs get the reference offsets). A leg with a placed foot gets its knee solved again at the reference lengths: the
// game's foot stays exactly where it is (second try: the first moved it 4-10 cm), the shin points straight at it.
TEST(feet_placed_legs_get_the_reference_offsets) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    auto idx = [&](const char* nm) { for (int i = 0; i < n; i++) if (names[i] == nm) return i; return -1; };
    std::vector<FTr> base(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    {   // both knees bent 40 deg
        std::vector<Quat> lq(n, QIdent);
        lq[idx("AMXX_L_Calf")] = QFromRotatorDeg(0, 40, 0);
        lq[idx("AMXX_R_Calf")] = QFromRotatorDeg(0, 40, 0);
        std::unique_ptr<bool[]> dd(new bool[n]);
        for (int i = 0; i < n; i++) dd[i] = true;
        ToComponent(base.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    }
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(pos);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    pl->SetLegBones(isLeg);
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    pl->SetPelvisRig(rig);
    ClipSet set;
    Clip c;
    c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = 0.05f; c.mirror = false;
    c.boardFeet.slide[0][0] = 0.01f;   // the left foot only, as good as unmoved
    set.clips.push_back(c);
    set.generation = 1;
    GameState gs{};
    gs.grind = true;
    // the game's pose: both ankles pushed off their shins (3 cm sideways, 2 cm shorter), the toes with them
    std::vector<FTr> game = base;
    for (int s = 0; s < 2; s++) {
        float d[3] = {0.f, 3.f, -2.f};
        QRotVec(TrQ(base[rig.calf[s]]), d[0], d[1], d[2]);
        for (int i = 0; i < n; i++) if (rig.footSide[i] == s) { game[i].px += d[0]; game[i].py += d[1]; game[i].pz += d[2]; }
    }
    std::vector<FTr> cs;
    for (int i = 0; i < 60; i++) {
        cs = game;
        pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
        cs = game;
        pl->PostApply(cs.data(), n);
    }
    auto local = [&](const std::vector<FTr>& p, int ch, int pa, float o[3]) {
        o[0] = p[ch].px - p[pa].px; o[1] = p[ch].py - p[pa].py; o[2] = p[ch].pz - p[pa].pz;
        QRotVec(QInv(TrQ(p[pa])), o[0], o[1], o[2]);
    };
    float o[3];
    const int lf = rig.foot[0], lc = rig.calf[0], lt = rig.toe[0];
    local(cs, lf, lc, o);   // the placed foot: back on its shin, at its length
    for (int k = 0; k < 3; k++) CHECK_NEAR(o[k], pos[lf * 3 + k], 0.01);
    CHECK(Dist(cs[lf], game[lf]) < 0.05f);   // the game's foot where it was, turned as it was, the toes on it
    CHECK(std::fabs(cs[lf].qx - game[lf].qx) + std::fabs(cs[lf].qy - game[lf].qy) + std::fabs(cs[lf].qz - game[lf].qz) + std::fabs(cs[lf].qw - game[lf].qw) < 1e-4f);
    CHECK(Dist(cs[lt], game[lt]) < 0.05f);
    local(cs, lc, rig.thigh[0], o);   // the knee on the thigh's axis too
    for (int k = 0; k < 3; k++) CHECK_NEAR(o[k], pos[lc * 3 + k], 0.01);
    const FeetProbe p = pl->LastFeet();   // what the game had, measured
    std::printf("placed leg: the game's ankle was %.1f deg off its shin, %+.1f cm\n", p.shinOff[0], p.shinLen[0]);
    CHECK(p.shinOff[0] > 3.f);
    CHECK_NEAR(p.thighOff[0], 0.0, 0.01);
    // the other foot is not placed: its leg is the game's, untouched
    for (int i = 0; i < n; i++) if (rig.footSide[i] == 1) CHECK_NEAR(Dist(cs[i], game[i]), 0.0, 1e-4);
}

// 2026-12-09 (review): a foot the game holds off the deck, lowered by the rise, stops on the deck's surface (it went
// through it, down to the -10 cm limit)
TEST(feet_auto_seat_rise_down_stops_on_the_deck) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    const std::vector<FTr> base = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    CHECK(rig.Ok());
    BoardPose deck;   // flat, under the left foot
    const FTr& F = base[rig.foot[0]];
    deck.p[0] = F.px; deck.p[1] = F.py; deck.p[2] = F.pz - 100.f;
    const float g0 = SoleGapOverDeck(base.data(), rig, 0, deck);
    CHECK(g0 > 50.f);   // measured (not "off the deck")
    deck.p[2] += g0 - 8.f;   // the game's sole 8 cm over the deck: free
    CHECK_NEAR(SoleGapOverDeck(base.data(), rig, 0, deck), 8.0, 1e-3);
    for (const float rise : {-3.f, -10.f}) {
        BoardFeet f;
        f.autoSeat = true;
        f.rise[0] = rise;
        std::vector<FTr> cs = base;
        CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &deck));
        const float g = SoleGapOverDeck(cs.data(), rig, 0, deck);
        std::printf("free foot 8 cm over the deck, rise %.0f cm: sole %.2f cm over the deck\n", rise, g);
        CHECK_NEAR(g, rise == -3.f ? 5.0 : 0.0, 0.1);   // lowered as asked, never under the deck
    }
}

// 2026-12-09 (review): a placed leg's reference offsets come in with the layer's weight (blend-in), not at once
TEST(feet_reference_offsets_follow_the_blend_in) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> base = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    std::vector<FTr> game = base;   // the left ankle pushed 3 cm off its shin
    {
        float d[3] = {0.f, 3.f, -2.f};
        QRotVec(TrQ(base[rig.calf[0]]), d[0], d[1], d[2]);
        for (int i = 0; i < n; i++) if (rig.footSide[i] == 0) { game[i].px += d[0]; game[i].py += d[1]; game[i].pz += d[2]; }
    }
    auto knee = [&](float blendIn, int frames) {   // how far the left knee moved from the game's after that many frames
        auto pl = std::make_unique<Player>();
        pl->SetRig(par.data(), n, RefMirror());
        pl->SetRefPositions(pos);
        pl->SetLegBones(isLeg);
        pl->SetPelvisRig(rig);
        ClipSet set;
        Clip c;
        c.file = "g"; c.name = "g"; c.states = ST_Grind; c.duration = 1.f; c.loop = true; c.hold = true; c.blendIn = blendIn; c.mirror = false;
        c.boardFeet.slide[0][0] = 0.01f;
        set.clips.push_back(c);
        set.generation = 1;
        GameState gs{};
        gs.grind = true;
        std::vector<FTr> cs;
        for (int i = 0; i < frames; i++) {
            cs = game;
            pl->Apply(cs.data(), n, &set, gs, 1.f / 60.f);
            cs = game;
            pl->PostApply(cs.data(), n);
        }
        return Dist(cs[rig.calf[0]], game[rig.calf[0]]);
    };
    const float full = knee(0.05f, 60), early = knee(2.f, 3);
    std::printf("reference offsets: knee moved %.2f cm in full, %.2f cm 3 frames into a 2 s blend-in\n", full, early);
    CHECK(full > 0.2f);
    CHECK(early < 0.25f * full);
}
