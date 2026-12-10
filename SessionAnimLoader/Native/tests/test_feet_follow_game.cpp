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
#include "../../../SessionStudio/model/body_model.h"
#include <cmath>
#include <cstdlib>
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
    d.Checkpoint("snap");
    d.clip().boardFeet.snap = false;   // an older clip saved with the snap off
    CHECK(d.BoardFeetOn() && d.FeetRiseMode());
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
        if (!snap) d.clip().boardFeet.snap = false;   // an older clip saved with the snap off
        Add(d, "AMXX_L_Thigh", QFromRotatorDeg(0, -15, 8));
        Add(d, "AMXX_L_Calf", QFromRotatorDeg(0, 12, 0));
        Add(d, "AMXX_Head", QFromRotatorDeg(0, 10, 0));
        CHECK(d.OldLegKeys() && !d.IsEditable(FIdx("AMXX_L_Thigh")));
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
        // 2026-12-09: the preview seats the feet whatever "snap" says (as the mod), so no exact place is promised here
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
    float worst = 0.f, worstFlat = 0.f;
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
                // 2026-12-10: a heel-up tip is no longer held inside the outline with the automatic seating (it is with the
                // snap): the foot may lie elsewhere on the deck's plane, never higher or lower (still seated)
                float upv[3] = {0.f, 0.f, 1.f};
                QRotVec(deck.q, upv[0], upv[1], upv[2]);
                const float dh = (autoPose[lf].px - seated[lf].px) * upv[0] + (autoPose[lf].py - seated[lf].py) * upv[1] + (autoPose[lf].pz - seated[lf].pz) * upv[2];
                worst = std::fmax(worst, std::fabs(dh));
                worstFlat = std::fmax(worstFlat, Dist(autoPose[lf], seated[lf]));
            }
    }
    std::printf("lift / roll / turn on a seated foot: worst %.4f cm higher or lower than the snap (%.2f cm on the deck's plane)\n", worst, worstFlat);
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
    for (const float rise : {-3.f, -10.f, -25.f}) {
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

// 2026-12-09 (owner: tricks follow the game's feet too): a trick's foot move plays in the air and is given back with the
// legs at the catch, unless the clip keeps its legs after the catch
TEST(feet_trick_moves_end_at_the_catch) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> game = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    auto run = [&](bool keepLegs, int phase) {   // how far the left foot is from the game's after 40 frames
        auto pl = std::make_unique<Player>();
        pl->SetRig(par.data(), n, RefMirror());
        pl->SetRefPositions(pos);
        pl->SetLegBones(isLeg);
        pl->SetPelvisRig(rig);
        std::string err;
        Clip c;
        const std::string js = std::string(R"({"format":"sanim","version":1,"name":"t","trigger":{"states":["Trick"]},"play":{"duration":2,"loop":false)") +
                               (keepLegs ? R"(,"legsAfterCatch":true)" : "") + R"(},"tracks":{},"boardFeet":{"left":{"slide":[10,0]}}})";
        CHECK(ParseClip(js, "t", c, err));
        c.blendIn = 0.05f;
        CHECK(FeetFollowGame(c.states) && EvalBoardFeet(c, 0.5f, false).autoSeat);
        ClipSet set;
        set.clips.push_back(c);
        set.generation = 1;
        std::vector<FTr> cs;
        for (int f = 0; f < 40; f++) {
            GameState g{false, false, false, false, 0.5f};
            g.kickflip = true; g.popSerial = 1; g.trickPhase = f < 12 ? 1 : phase;
            cs = game;
            pl->Apply(cs.data(), n, &set, g, 1.f / 60.f);
            cs = game;
            pl->PostApply(cs.data(), n);
        }
        return Dist(cs[rig.foot[0]], game[rig.foot[0]]);
    };
    const float air = run(false, 1), caught = run(false, 3), kept = run(true, 3);
    std::printf("trick foot slide 10 cm: %.2f cm in the air, %.2f cm after the catch, %.2f cm kept after the catch\n", air, caught, kept);
    CHECK(air > 8.f);
    CHECK(caught < 0.05f);
    CHECK(kept > 8.f);
    CHECK(FeetFollowGame(ST_Landing) && FeetFollowGame(ST_Trick) && FeetFollowGame(ST_Grind));   // 2026-12-10: landings too
}

// 2026-12-09 (owner: Ollie_RGS_regular_2, the right leg jumped in the air). Three causes, each made smooth for every clip:

// 1. Studio's deck snapped "straight up" each time the board crossed 45 deg (an ollie leans about that much); it now plays
// the mod's rule (turned toward the board while within 45 deg, else kept), so it never turns more than the board does
TEST(feet_deck_does_not_snap_at_45_degrees) {
    FigureRec r; r.figure = "Manual_RGS_regular"; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == FIdx("AMXX_L_Calf") || b == FIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
        BoardPose bp;
        bp.p[2] = 7.f;
        bp.q = QFromRotatorDeg(60.f * i / 30.f, 0, 0);   // the board leans from 0 to 60 deg over the second
        r.board.push_back(bp);
    }
    EditorDoc d;
    std::string err;
    FigureVariant v; v.state = ST_Manual;
    CHECK(d.LoadSkeleton(Skel(), err) && d.LoadFigure(FigureToJson(r), v, err));
    d.NewClip(v);
    d.clip().hold = false;
    float worst = 0.f;
    BoardPose prev;
    for (int i = 0; i <= 58; i++) {
        BoardPose b;
        CHECK(d.DeckFor(i / 60.f, b));
        if (i > 0) worst = std::fmax(worst, 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(b.q, prev.q)))) * 57.29578f);
        prev = b;
    }
    std::printf("deck leaning 0-60 deg: at most %.2f deg a frame\n", worst);
    CHECK(worst < 2.5f);   // the board turns 1 deg a frame; the old snap was 45
}

// 2. A pop takes the game's sole off the deck in one frame: the seat weight now goes there over kSeatBlendS (mod)
TEST(feet_seat_weight_changes_over_a_tenth_of_a_second) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> game = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(pos);
    pl->SetLegBones(isLeg);
    pl->SetPelvisRig(rig);
    std::string err;
    Clip c;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"m","trigger":{"states":["Manual"]},"play":{"duration":1,"loop":true},"tracks":{},"boardFeet":{"left":{"slide":[0.5,0]}}})", "m", c, err));
    c.blendIn = 0.01f;
    ClipSet set;
    set.clips.push_back(c);
    set.generation = 1;
    BoardPose deck;   // flat, under the left foot: the game's sole on it
    const FTr& F = game[rig.foot[0]];
    deck.p[0] = F.px; deck.p[1] = F.py; deck.p[2] = F.pz - 100.f;
    deck.p[2] += SoleGapOverDeck(game.data(), rig, 0, deck);
    float worst = 0.f, prev[3] = {0.f, 0.f, 0.f};
    std::vector<FTr> cs;
    for (int f = 0; f < 60; f++) {
        GameState g{true, false, false, false, 0.5f};
        g.boardOk = true;
        g.board = deck;
        std::vector<FTr> in = game;   // from frame 30 the game lifts its foot 10 cm in one frame (a pop): its sole 10 cm over the deck
        if (f >= 30) for (int b = 0; b < n; b++) if (rig.footSide[b] == 0) in[b].pz += 10.f;
        cs = in;
        pl->Apply(cs.data(), n, &set, g, 1.f / 60.f);
        cs = in;
        pl->PostApply(cs.data(), n);
        const FTr& P = cs[rig.foot[0]];
        if (f >= 30) worst = std::fmax(worst, std::sqrt((P.px - prev[0]) * (P.px - prev[0]) + (P.py - prev[1]) * (P.py - prev[1]) + (P.pz - prev[2]) * (P.pz - prev[2])));
        prev[0] = P.px; prev[1] = P.py; prev[2] = P.pz;
    }
    FTr up = game[rig.foot[0]];
    up.pz += 10.f;
    std::printf("game foot lifted 10 cm in a frame: the placed foot moves at most %.2f cm a frame, ends %.2f cm from the game's\n", worst, Dist(cs[rig.foot[0]], up));
    CHECK(worst < 3.f);    // about 10 cm over 6 frames, not at once
    CHECK(Dist(cs[rig.foot[0]], up) < 1.f);   // then free: the game's foot (slid 0.5 cm)
}

// 3. A slide out of the leg's reach was shortened to nothing when the game's own leg was at its reach (the whole slide
// went at once); it now shortens smoothly as the game's foot goes away from the hip
TEST(feet_slide_out_of_reach_shortens_smoothly) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    const std::vector<FTr> base = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    const int ft = rig.foot[0], th = rig.thigh[0];
    float dir[3] = {base[ft].px - base[th].px, base[ft].py - base[th].py, base[ft].pz - base[th].pz};
    const float l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    for (float& x : dir) x /= l;
    BoardFeet f;
    f.slide[0][0] = 6.f; f.slide[0][1] = 6.f;
    float worst = 0.f, prev[3] = {0.f, 0.f, 0.f};
    for (int i = 0; i <= 80; i++) {   // the game's foot pulled 0 -> 20 cm away from the hip (past the leg's reach)
        std::vector<FTr> cs = base;
        const float e = 0.25f * i;
        for (int b = 0; b < n; b++) if (rig.footSide[b] == 0) { cs[b].px += dir[0] * e; cs[b].py += dir[1] * e; cs[b].pz += dir[2] * e; }
        ApplyBoardFeet(cs.data(), n, rig, f);
        const FTr& P = cs[ft];
        if (i > 0) worst = std::fmax(worst, std::sqrt((P.px - prev[0]) * (P.px - prev[0]) + (P.py - prev[1]) * (P.py - prev[1]) + (P.pz - prev[2]) * (P.pz - prev[2])));
        prev[0] = P.px; prev[1] = P.py; prev[2] = P.pz;
    }
    std::printf("game foot pulled past the reach (2.5 mm steps): the slid foot moves at most %.2f cm a step\n", worst);
    CHECK(worst < 1.f);
}

// 2026-12-10 (owner: the foot jumped as soon as it was dragged): a drag of 3 cm moves the foot about 3 cm, never a leap, even
// with the board leaned 40 deg against a level foot (Ollie_RGS_regular_2 at the pop: 28 cm of slide were asked)
TEST(feet_drag_never_leaps) {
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
    std::string skel, text, fig, err;
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "Ollie_RGS_regular_2.sanim", text)) return;
    for (int side = 0; side < 2; side++)
    for (float t : {0.05f, 0.2f, 0.45f})
    for (int ax = 0; ax < 3; ax++)
    for (float step : {-3.f, 3.f}) {
        EditorDoc d;
        d.lockKnee = false;
        if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, "o", err)) return;
        const FigureVariant v = VariantOfClip(d.clip());
        if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, "o", err)) return;
        const int ft = FIdx(side == 0 ? "AMXX_L_Foot" : "AMXX_R_Foot");
        std::vector<FTr> a, b;
        d.ComponentPose(t, a, false);
        float target[3] = {a[ft].px, a[ft].py, a[ft].pz};
        target[ax] += step;
        const bool ok = ax == 2 ? d.BoardFootRiseTo(side, target, t) : d.BoardFootTo(side, target, t);
        d.ComponentPose(t, b, false);
        const float dx = b[ft].px - a[ft].px, dy = b[ft].py - a[ft].py, dz = b[ft].pz - a[ft].pz;
        std::printf("drag side%d t%.2f axis%c %+.0f ok%d: foot moved (%.1f %.1f %.1f)\n", side, t, "XYZ"[ax], step, (int)ok, dx, dy, dz);
        CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) < 7.f);   // a leaned deck lifts the foot a little as it slides (was up to 19 cm)
    }
}

// 2026-12-10 (owner: HeelFlip_RGS_regular_2, the left foot jerked and its toes bent in mid-air). During the flip the deck
// rule keeps the last upright turn while the board spins, and the game sole was 21 cm UNDER that deck: it counted as
// seated. A foot is now seated only on a deck it can be on (the sole at most 5 cm under it, free from 8; the board within
// 25 deg of the deck, free from 35). The installed manuals and grinds sink 4.2 cm at most and their board never leaves
// the deck: unchanged.
TEST(feet_never_seated_on_a_deck_they_are_not_on) {
    CHECK(SeatTarget(0.f) == 1.f && SeatTarget(-4.24f) == 1.f && SeatTarget(-5.f) == 1.f);   // a manual's sunk sole
    CHECK(SeatTarget(-6.5f) > 0.f && SeatTarget(-6.5f) < 1.f);                               // smooth between
    CHECK(SeatTarget(-8.f) == 0.f && SeatTarget(-21.f) == 0.f);                               // under the deck: free
    CHECK(SeatTarget(3.5f) == SeatWeight(3.5f) && SeatTarget(6.f) == 0.f);                   // over it: as before
    const Quat up = QIdent;
    CHECK(DeckTrust(up, QFromRotatorDeg(0, 0, 20)) == 1.f);
    CHECK(DeckTrust(up, QFromRotatorDeg(0, 0, 30)) > 0.f && DeckTrust(up, QFromRotatorDeg(0, 0, 30)) < 1.f);
    CHECK(DeckTrust(up, QFromRotatorDeg(0, 0, 40)) == 0.f && DeckTrust(up, QFromRotatorDeg(0, 0, 156)) == 0.f);
    CHECK(SeatTarget(0.f, DeckTrust(up, QFromRotatorDeg(0, 0, 156))) == 0.f);                // a flipping board: free

    // the owner's clip (skipped without it): in the air, the left toes stay the game's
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
    std::string skel, text, fig, err;
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "HeelFlip_RGS_regular_2.sanim", text)) return;
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.OpenClip(text, "h", err)) return;
    const FigureVariant v = VariantOfClip(d.clip());
    if (!read(dir + "_figures/" + FigureKey(v) + ".json", fig) || !d.LoadFigure(fig, v, err) || !d.OpenClip(text, "h", err)) return;
    EditorDoc g = d;
    g.ResetFeet();
    const auto& sk = d.skeleton();
    const PelvisRig rig = BuildPelvisRig(sk.names, sk.parents.data(), (int)sk.names.size());
    const int ft = rig.foot[0], toe = rig.toe[0];
    float worst = 0.f;
    std::vector<FTr> a, ga;
    for (float t = 0.37f; t <= 0.535f; t += 1.f / 60.f) {
        d.ComponentPose(t, a, false);
        g.ComponentPose(t, ga, false);
        const Quat ra = QMul(QInv(TrQ(a[ft])), TrQ(a[toe])), rg = QMul(QInv(TrQ(ga[ft])), TrQ(ga[toe]));
        worst = std::fmax(worst, 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(ra, rg)))) * 57.29578f);
    }
    std::printf("heelflip in the air: left toes at most %.1f deg from the game's (were 29-34)\n", worst);
    CHECK(worst < 2.f);
}

// the same rule in the mod: a board that flips over under a seated foot frees it (over kSeatBlendS), the game's foot again
TEST(feet_player_frees_a_foot_when_the_board_flips) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> game = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(pos);
    pl->SetLegBones(isLeg);
    pl->SetPelvisRig(rig);
    std::string err;
    Clip c;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"m","trigger":{"states":["Manual"]},"play":{"duration":1,"loop":true},"tracks":{},"boardFeet":{"left":{"slide":[0.5,0]}}})", "m", c, err));
    c.blendIn = 0.01f;
    ClipSet set;
    set.clips.push_back(c);
    set.generation = 1;
    BoardPose deck;   // flat, the game's sole 1.5 cm over it: seated, the foot goes down onto it
    const FTr& F = game[rig.foot[0]];
    deck.p[0] = F.px; deck.p[1] = F.py; deck.p[2] = F.pz - 100.f;
    deck.p[2] += SoleGapOverDeck(game.data(), rig, 0, deck) - 1.5f;
    std::vector<FTr> cs;
    float seatedDz = 0.f;
    for (int f = 0; f < 60; f++) {
        GameState g{true, false, false, false, 0.5f};
        g.boardOk = true;
        g.board = deck;
        if (f >= 30) g.board.q = QFromRotatorDeg(0, 0, 156.f);   // from frame 30 the board is upside down (a flip)
        cs = game;
        pl->Apply(cs.data(), n, &set, g, 1.f / 60.f);
        cs = game;
        pl->PostApply(cs.data(), n);
        if (f == 29) seatedDz = cs[rig.foot[0]].pz - F.pz;
    }
    const float freeDz = cs[rig.foot[0]].pz - F.pz;
    std::printf("board flipped under a seated foot: foot %.2f cm under the game's seated, %.2f cm after the flip\n", -seatedDz, -freeDz);
    CHECK(seatedDz < -1.f);                  // seated: down onto the deck
    CHECK(std::fabs(freeDz) < 0.3f);         // free again: the game's height
}

// 2026-12-10 (owner: Ollie toes bent 50 deg, KickFlip legs stuttering): at the pop the board kicks up about 10 deg a
// frame and the game's sole hovers 2-6 cm over it; seated, a slid foot swung with the board and the toes were laid on a
// tilted deck. A trick clip never seats its feet before its landing marker (TrickSeatsAt), in the mod and in Studio.
TEST(feet_trick_not_seated_before_its_landing) {
    CHECK(!TrickSeatsAt(true, true, 0.5f, 0.2f) && TrickSeatsAt(true, true, 0.5f, 0.5f) && TrickSeatsAt(true, true, 0.5f, 0.7f));
    CHECK(TrickSeatsAt(true, false, 0.5f, 0.2f));    // an older clip without markers: as before
    CHECK(TrickSeatsAt(false, true, 0.5f, 0.2f));    // not a trick: as before
    // the player: the game's sole 1.5 cm over a flat deck under the left foot; seated, the foot goes down onto it
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> game = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    BoardPose deck;
    const FTr& F = game[rig.foot[0]];
    deck.p[0] = F.px; deck.p[1] = F.py; deck.p[2] = F.pz - 100.f;
    deck.p[2] += SoleGapOverDeck(game.data(), rig, 0, deck) - 1.5f;
    auto run = [&](bool markers) {
        auto pl = std::make_unique<Player>();
        pl->SetRig(par.data(), n, RefMirror());
        pl->SetRefPositions(pos);
        pl->SetLegBones(isLeg);
        pl->SetPelvisRig(rig);
        std::string err;
        Clip c;
        CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"t","trigger":{"states":["Trick"]},"play":{"duration":1,"loop":false},"tracks":{},"boardFeet":{"left":{"slide":[0.5,0]}}})", "t", c, err));
        c.blendIn = 0.01f;
        c.markers.ok = markers;
        c.markers.air = 0.1f; c.markers.catchT = 0.3f; c.markers.land = 0.5f; c.markers.ground = 0.6f;
        CHECK(BindClip(c, names, err));
        ClipSet set;
        set.clips.push_back(c);
        set.generation = 1;
        std::vector<FTr> cs;
        for (int f = 0; f < 12; f++) {   // just after the pop: before the landing marker
            GameState g{false, false, false, false, 0.5f};
            g.kickflip = true; g.popSerial = 1; g.trickPhase = 1;
            g.boardOk = true;
            g.board = deck;
            cs = game;
            pl->Apply(cs.data(), n, &set, g, 1.f / 60.f);
            cs = game;
            pl->PostApply(cs.data(), n);
        }
        return cs[rig.foot[0]].pz - F.pz;
    };
    const float withMarkers = run(true), older = run(false);
    std::printf("trick just after the pop, sole 1.5 cm over the deck: foot %.2f cm from the game's height (older clip without markers: %.2f)\n", withMarkers, older);
    CHECK(std::fabs(withMarkers) < 0.3f);   // not seated: the game's foot (slid 0.5 cm along the deck)
    CHECK(older < -1.f);                    // as before: seated
}

// 2026-12-10 (owner: Studio stuttered where the game was smooth). Studio replayed the seat weight on a 1/60 s grid that
// started at t - 0.1 s, so the grid moved with t and the weight rose in steps of 1/6 between two frames (the feet jumped
// 2-2.4 cm, Ollie_RGS_regular_2 and Treflip_RGS_regular_5 after the landing). The grid is now fixed to the clip's start.
TEST(feet_studio_seat_weight_is_continuous) {
    const std::vector<FTr> game = Bent();
    const PelvisRig rg = BuildPelvisRig(RefNames(), RefParents().data(), 70);
    BoardPose under;   // flat, under the left foot, its sole on it
    const FTr& F = game[rg.foot[0]];
    under.p[0] = F.px; under.p[1] = F.py; under.p[2] = F.pz - 100.f;
    under.p[2] += SoleGapOverDeck(game.data(), rg, 0, under);
    FigureRec r; r.figure = "Manual_RGS_regular"; r.bones = 70;
    for (int i = 0; i < 31; i++) {
        r.times.push_back(i / 30.f);
        r.ratios.push_back(i / 30.f);
        for (int b = 0; b < 70; b++) r.frames.push_back(b == FIdx("AMXX_L_Calf") || b == FIdx("AMXX_R_Calf") ? QFromRotatorDeg(0, 40, 0) : QIdent);
        BoardPose bp = under;
        if (i >= 15) bp.p[2] -= 300.f;   // the board drops away from the feet in one frame (0.5 s)
        r.board.push_back(bp);
    }
    EditorDoc d;
    std::string err;
    FigureVariant v; v.state = ST_Manual;
    CHECK(d.LoadSkeleton(Skel(), err) && d.LoadFigure(FigureToJson(r), v, err));
    d.NewClip(v);
    d.clip().hold = false;
    d.clip().boardFeet.slide[0][0] = 0.5f;
    float worstW = 0.f, prevW = -1.f, first = -1.f, last = -1.f;
    for (int ms = 400; ms <= 700; ms++) {
        const float t = ms / 1000.f;
        BoardFeet f = d.FeetAt(t);
        f.slide[0][0] = 0.5f;
        float w[2];
        d.SeatWeightsFor(t, f, w);
        if (prevW >= 0.f && w[0] >= 0.f) worstW = std::fmax(worstW, std::fabs(w[0] - prevW));
        if (ms == 400) first = w[0];
        last = w[0];
        prevW = w[0];
    }
    std::printf("Studio seat weight as the board drops away: %.2f -> %.2f, at most %.4f a millisecond (1/6 steps before)\n", first, last, worstW);
    CHECK(first > 0.99f && last < 0.01f);   // seated, then free
    CHECK(worstW < 0.0125f);                // 1 / kSeatBlendS a second (0.01 a ms), never a step
}

// 2026-12-10 (owner: a toe tip snapped 16 deg back and forth, HeelFlip_RGS_regular_4): rolled near 90 deg the sole stood
// square to the shin and "toward the knee" chose its side at random, so the heel / toe lift went one way then the other.
// The side is now the one of the game's own foot (SoleNormal while a foot is placed)
TEST(feet_roll_near_90_degrees_is_continuous) {
    const auto par = RefParents();
    const auto names = RefNames();
    const int n = (int)par.size();
    const auto pos = RefPositions();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    const int ft = rig.foot[0];
    float worst = 0.f, at = 0.f;
    // the game's foot tipped 25 deg against its shin about each of its axes: the rolled sole stands square to the shin
    // somewhere inside -90..90
    for (int axis = 0; axis < 3; axis++) for (float tip : {-25.f, 25.f}) {
    std::vector<Quat> lq(n, QIdent);
    lq[FIdx("AMXX_L_Calf")] = QFromRotatorDeg(0, 40, 0);
    lq[FIdx("AMXX_R_Calf")] = QFromRotatorDeg(0, 40, 0);
    lq[ft] = axis == 0 ? QFromRotatorDeg(tip, 0, 0) : axis == 1 ? QFromRotatorDeg(0, tip, 0) : QFromRotatorDeg(0, 0, tip);
    std::unique_ptr<bool[]> dd(new bool[n]);
    for (int i = 0; i < n; i++) dd[i] = true;
    std::vector<FTr> game(n, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    ToComponent(game.data(), par.data(), n, lq.data(), (const float (*)[3])pos.data(), dd.get());
    const float kneeOut = 0.f;
    {
    Quat prev = QIdent;
    for (int i = 0; i <= 720; i++) {
        const float roll = -90.f + i * 0.25f;
        BoardFeet f;
        f.roll[0] = roll;
        f.lift[0] = 8.f;
        f.knee[0] = kneeOut;   // the shin leaned sideways: square to the rolled sole before 90 deg
        f.autoSeat = true;     // in the air (free): the path a trick's foot takes before its landing
        f.seatW[0] = f.seatW[1] = 0.f;
        BoardPose away;
        away.p[2] = -300.f;
        std::vector<FTr> cs = game;
        CHECK(ApplyBoardFeet(cs.data(), n, rig, f, &away));
        const Quat q = TrQ(cs[ft]);
        if (i > 0) {
            const float d = 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(q, prev)))) * 57.29578f;
            if (d > worst) { worst = d; at = roll; }
        }
        prev = q;
    }
    }
    }
    std::printf("foot rolled -90..90 deg with a lift of 8: at most %.2f deg per 0.25 deg of roll (at %.2f)\n", worst, at);
    CHECK(worst < 1.f);   // the lift flipped 16 deg before
}

// 2026-12-10 (owner: the trick -> landing transition was not fluid). Studio now starts a linked landing with the trick's
// foot moves at its end (EditorDoc::LinkStartToTrick); in game the trick layer fades out while the landing fades in: the
// foot must go on from where the trick left it, with no dip nor overshoot through the cross-fade
TEST(feet_trick_to_its_landing_in_the_player) {
    const auto par = RefParents();
    const auto names = RefNames();
    const auto pos = RefPositions();
    const int n = (int)par.size();
    const std::vector<FTr> game = Bent();
    const PelvisRig rig = BuildPelvisRig(names, par.data(), n);
    std::vector<bool> isLeg(n);
    for (int i = 0; i < n; i++) isLeg[i] = IsLegBone(names[i]);
    auto pl = std::make_unique<Player>();
    pl->SetRig(par.data(), n, RefMirror());
    pl->SetRefPositions(pos);
    pl->SetLegBones(isLeg);
    pl->SetPelvisRig(rig);
    std::string err;
    Clip trick, land;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"t","link":"L1","trigger":{"states":["Trick"],"trick":"Ollie"},"play":{"duration":0.6,"loop":false,"legsAfterCatch":true,"markers":{"air":0.1,"catch":0.3,"land":0.5,"ground":0.6}},"tracks":{},"boardFeet":{"left":{"slide":[10,0]}}})", "t", trick, err));
    CHECK(trick.markers.ok);
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"l","link":"L1","trigger":{"states":["Landing"],"trick":"Ollie"},"play":{"duration":1,"loop":false},"tracks":{},"boardFeet":{"left":{"keys":[{"t":0,"slide":[10,0]},{"t":1,"slide":[0,0]}]}}})", "l", land, err));
    CHECK(BindClip(trick, names, err) && BindClip(land, names, err));
    ClipSet set;
    set.clips.push_back(trick);
    set.clips.push_back(land);
    set.generation = 1;
    const int ft = rig.foot[0];
    auto off = [&](const std::vector<FTr>& cs) { return Dist(cs[ft], game[ft]); };
    std::vector<float> o;
    for (int f = 0; f < 90; f++) {
        GameState g{false, false, false, false, 0.5f};
        if (f < 30) { g.kickflip = true; g.popSerial = 1; g.trickPhase = f < 6 ? 0 : f < 18 ? 1 : f < 24 ? 3 : 4; g.trickHash = TrickHash("Ollie"); }   // pop, air, catch, IsLanding
        else { g.landing = true; g.popSerial = 1; g.landTrickHash = TrickHash("Ollie"); g.landStance = STANCE_Normal; g.groundStance = STANCE_Normal; }
        std::vector<FTr> cs = game;
        pl->Apply(cs.data(), n, &set, g, 1.f / 60.f);
        cs = game;
        pl->PostApply(cs.data(), n);
        o.push_back(off(cs));
    }
    float worstStep = 0.f, atF = 0.f, worstRise = 0.f;
    for (int f = 25; f < 90; f++) {
        const float st = std::fabs(o[f] - o[f - 1]);
        if (st > worstStep) { worstStep = st; atF = (float)f; }
        if (f > 30) worstRise = std::fmax(worstRise, o[f] - o[f - 1]);   // the landing only takes the slide down
    }
    std::printf("trick -> its landing, foot slid 10 cm: %.2f cm at the trick's end, %.2f / %.2f / %.2f cm 5 / 15 / 30 frames into the landing; biggest step %.2f cm (frame %.0f), biggest rise %.2f\n",
                o[29], o[35], o[45], o[60], worstStep, atF, worstRise);
    CHECK(o[29] > 9.f);
    CHECK(worstStep < 0.6f);      // no jump through the cross-fade (the landing takes 10 cm down over 1 s: 0.17 a frame)
    CHECK(worstRise < 0.05f);     // nor an overshoot
}

// 2026-12-10: landings follow the game's feet too; the owner's older landings with leg keys convert (their figure is the
// trick's ground tail, as Studio builds it), and Undo gives the file back as it was (skipped without them)
TEST(feet_convert_the_installed_landings_with_leg_keys) {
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
    if (!read(dir + "_skeleton.json", skel)) return;
    for (const char* name : {"Landing-LaserFlip_RGS_regular.sanim", "Landing-Treflip_RGS_regular.sanim"}) {
        std::string text, fig;
        EditorDoc d;
        if (!read(dir + name, text) || !d.LoadSkeleton(skel, err) || !d.OpenClip(text, name, err)) { std::printf("conv %s: cannot open\n", name); continue; }
        FigureVariant lv = VariantOfClip(d.clip());
        if (lv.trick.empty()) lv.trick = d.clip().trick;
        FigureVariant tv = lv; tv.state = ST_Trick;
        FigureRec tr, tail;
        if (!read(dir + "_figures/" + FigureKey(tv) + ".json", fig) || !ParseFigure(fig, tr, err)) { std::printf("conv %s: no trick figure %s\n", name, FigureKey(tv).c_str()); continue; }
        d.FaceBoardForward(tr);
        if (!GroundTailFigure(tr, tail)) { std::printf("conv %s: no ground tail\n", name); continue; }
        tail.figure = FigureKey(lv);
        if (!d.LoadFigure(FigureToJson(tail), lv, err) || !d.OpenClip(text, name, err)) { std::printf("conv %s: load failed %s\n", name, err.c_str()); continue; }
        const std::string before = d.SaveText(err);
        const bool old = d.OldLegKeys();
        if (!old) continue;   // converted since
        float worst = -1.f, turned = -1.f;
        const bool ok = old && d.ConvertLegKeys(0.f, &worst, &turned);
        const bool gone = !d.OldLegKeys();
        const bool undone = d.Undo() && d.SaveText(err) == before;
        std::printf("convert %s: old leg keys %d, converted %d (worst ankle miss %.2f cm, foot turned %.1f deg), leg keys gone %d, undo restores the file %d\n", name, (int)old, (int)ok, worst, turned, (int)gone, (int)undone);
        CHECK(ok && gone && undone);
    }
}

// 2026-12-10 (owner: a foot on its tip, heel up, slid to the deck's right edge but stopped at its middle going left): with
// the automatic seating the heel-up tip is no longer held inside the deck's outline; dragged across 0.5 cm a frame it goes
// on to the other edge (on the owner's recordings, skipped without them)
TEST(feet_heel_up_foot_slides_across_the_whole_deck) {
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
    if (!read(dir + "_skeleton.json", skel)) return;
    for (const char* key : {"Manual_RGS_regular", "Grind-BS_Smith_RGS_regular"}) {
        FigureVariant v;
        if (!ParseFigureKey(key, v)) continue;
        std::string fig;
        EditorDoc base;
        if (!read(dir + "_figures/" + std::string(key) + ".json", fig) || !base.LoadSkeleton(skel, err) || !base.LoadFigure(fig, v, err)) continue;
        base.NewClip(v);
        const float t = base.IsHold() ? base.HeldViewTime() : 0.f;
        const PelvisRig rig = BuildPelvisRig(base.skeleton().names, base.skeleton().parents.data(), base.BoneCount());
        for (int side = 0; side < 2; side++)
        for (float lift : {0.f, 25.f}) {
            EditorDoc d = base;
            if (lift > 0.f) d.BoardFootLiftBy(side, lift, t);
            BoardPose deck;
            if (!d.DeckFor(t, deck)) continue;
            float dy[3] = {0.f, 1.f, 0.f};
            QRotVec(deck.q, dy[0], dy[1], dy[2]);
            const int ft = rig.foot[side];
            auto across = [&](const std::vector<FTr>& p) { return (p[ft].px - deck.p[0]) * dy[0] + (p[ft].py - deck.p[1]) * dy[1] + (p[ft].pz - deck.p[2]) * dy[2]; };
            std::vector<FTr> p;
            d.ComponentPose(t, p, false);
            const float y0 = across(p);
            float minY = y0, maxY = y0, stuckAt = 1e9f;
            for (int dir2 = -1; dir2 <= 1; dir2 += 2) {
                EditorDoc e = d;
                e.ComponentPose(t, p, false);
                float last = across(p);
                for (int i = 0; i < 60; i++) {   // the arrow dragged 0.5 cm a frame
                    e.ComponentPose(t, p, false);
                    const float tg[3] = {p[ft].px + dy[0] * 0.5f * dir2, p[ft].py + dy[1] * 0.5f * dir2, p[ft].pz + dy[2] * 0.5f * dir2};
                    e.BoardFootTo(side, tg, t);
                    e.ComponentPose(t, p, false);
                    const float y = across(p);
                    if (std::fabs(y - last) < 0.05f && stuckAt > 1e8f) stuckAt = y;
                    last = y;
                    minY = std::fmin(minY, y); maxY = std::fmax(maxY, y);
                }
            }
            const BoardFeet f = d.FeetAt(t);
            std::printf("heel-up %s %c lift %2.0f: starts at %.1f cm across the deck, dragged to %.1f .. %.1f (first stop at %.1f)\n", key, side ? 'R' : 'L', f.lift[side], y0, minY, maxY, stuckAt > 1e8f ? 99.f : stuckAt);
            if (lift > 0.f && std::string(key) == "Manual_RGS_regular") CHECK(maxY > 8.f);   // over the middle to the far edge (stopped near -5 before)
        }
    }
}

// 2026-12-10 (owner: in a kickflip the foot could not be dragged across the whole board, "as if the board under the feet
// were shifted from the one drawn"). The board drawn and the deck the feet use are the same; a trick's foot before its
// landing is free, and Studio solved the drag on the deck's plane (a direction nearly out of reach on a leaned board),
// then a free foot could only slide in its sole's plane. Now solved the player's way, the slide and the rise together:
// the back foot tucked up at 0.4 s goes across until the leg is straight or the foot meets the hip (recording only, a new
// clip; skipped without it)
TEST(feet_free_foot_dragged_across_goes_as_far_as_the_leg) {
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
    FigureVariant v;
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "_figures/KickFlip_RGS_regular.json", fig) || !ParseFigureKey("KickFlip_RGS_regular", v)) return;
    EditorDoc base;
    if (!base.LoadSkeleton(skel, err) || !base.LoadFigure(fig, v, err)) return;
    base.NewClip(v);
    const PelvisRig rig = BuildPelvisRig(base.skeleton().names, base.skeleton().parents.data(), base.BoneCount());
    const float t = 0.4f;
    const int side = 1, ft = rig.foot[side];
    BoardPose deck;
    if (!base.BoardAt(t, deck) || !(t < base.Markers().land)) return;
    float dy[3] = {0.f, 1.f, 0.f};
    QRotVec(deck.q, dy[0], dy[1], dy[2]);
    auto across = [&](const std::vector<FTr>& p) { return (p[ft].px - deck.p[0]) * dy[0] + (p[ft].py - deck.p[1]) * dy[1] + (p[ft].pz - deck.p[2]) * dy[2]; };
    std::vector<FTr> p;
    base.ComponentPose(t, p, false);
    const float y0 = across(p);
    float lo = y0, hi = y0;
    for (int dir2 = -1; dir2 <= 1; dir2 += 2) {
        EditorDoc e = base;
        for (int i = 0; i < 40; i++) {   // the arrow dragged 0.5 cm a frame
            e.ComponentPose(t, p, false);
            const float tg[3] = {p[ft].px + dy[0] * 0.5f * dir2, p[ft].py + dy[1] * 0.5f * dir2, p[ft].pz + dy[2] * 0.5f * dir2};
            e.BoardFootTo(side, tg, t);
            e.ComponentPose(t, p, false);
            lo = std::fmin(lo, across(p)); hi = std::fmax(hi, across(p));
        }
    }
    std::printf("kickflip back foot at 0.4 s dragged across the deck: from %.1f to %.1f .. %.1f cm (the deck's edges at +-10.25)\n", y0, lo, hi);
    CHECK(lo < y0 - 15.f && hi > y0 + 7.f);   // it stopped at -4.9 .. 6.9 with the leg bent (42 %)
}

// 2026-12-10 (owner, Manual_RGS_regular_6, left foot heel up 21 deg: "once the tip passes the middle of the deck the foot
// goes through the board"). Measured on the drawn shoe (body.glb): up to 5.2 cm inside the deck. A shoe carried past the
// outline counted as off the deck from 2 cm of carry and was lifted as in the air (about the ankle), so its toes, still
// over the deck, went down into it. It is only off the deck once its heel, ball and tip all are. On the recording (a new
// manual, the pose of the report) the shoe stays on the surface all along the gesture (skipped without the files)
TEST(feet_heel_up_foot_slid_toward_its_heel_edge_never_goes_into_the_deck) {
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
    std::string skel, fig, glb, err;
    FigureVariant v;
    if (!read(dir + "_skeleton.json", skel) || !read(dir + "_figures/Manual_RGS_regular.json", fig) || !ParseFigureKey("Manual_RGS_regular", v)) return;
    if (!read("C:/Users/Ezear/Documents/My Workspace/Session_mods/SessionStudio/dist/body.glb", glb)) return;
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return;
    d.NewClip(v);
    d.clip().hold = false;
    BodyModel bm; BodyRig br;
    if (!LoadBodyModel(glb, bm, err) || !BindBodyModel(bm, d.skeleton(), br, err)) return;
    const float t = 1.5f;
    const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), d.BoneCount());
    BoardPose deck;
    if (!d.DeckFor(t, deck)) return;
    float dx[3] = {1, 0, 0}, dy[3] = {0, 1, 0}, up[3] = {0, 0, 1};
    QRotVec(deck.q, dx[0], dx[1], dx[2]); QRotVec(deck.q, dy[0], dy[1], dy[2]); QRotVec(deck.q, up[0], up[1], up[2]);
    auto halfWidth = [](float x) { const float ax = std::fabs(x), flat = 39.75f - 10.25f; if (ax <= flat) return 10.25f; const float dd = ax - flat; return dd >= 10.25f ? -1.f : std::sqrt(10.25f * 10.25f - dd * dd); };
    float worst = 99.f, prevToe = 1e9f, worstStep = 0.f;
    for (float s0 = -2.5f; s0 >= -12.01f; s0 -= 0.5f) {
        d.clip().boardFeet.slide[0][0] = s0;
        d.clip().boardFeet.slide[0][1] = -5.2f;
        d.clip().boardFeet.lift[0] = 21.1f;
        std::vector<FTr> p;
        d.ComponentPose(t, p, false);
        Mesh mesh;
        SkinBodyModel(bm, br, p, {}, mesh);
        for (size_t tri = 0; tri < mesh.triBone.size(); tri++) {
            const int b = mesh.triBone[tri];
            if (b != rig.foot[0] && b != rig.toe[0]) continue;
            for (int c = 0; c < 3; c++) {
                const MeshVertex& mv = mesh.verts[mesh.idx[tri * 3 + c]];
                const float r[3] = {mv.pos[0] - deck.p[0], mv.pos[1] - deck.p[1], mv.pos[2] - deck.p[2]};
                const float x = r[0] * dx[0] + r[1] * dx[1] + r[2] * dx[2], y = r[0] * dy[0] + r[1] * dy[1] + r[2] * dy[2], z = r[0] * up[0] + r[1] * up[1] + r[2] * up[2];
                if (std::fabs(y) > halfWidth(x)) continue;
                worst = std::fmin(worst, z - (kDeckTopOverFlipper + DeckKick(x)));
            }
        }
        const FTr& T = p[rig.toe[0]];
        const float toeY = (T.px - deck.p[0]) * dy[0] + (T.py - deck.p[1]) * dy[1] + (T.pz - deck.p[2]) * dy[2];
        if (prevToe < 1e8f) worstStep = std::fmax(worstStep, std::fabs(toeY - prevToe));
        prevToe = toeY;
    }
    std::printf("heel-up foot slid toward its heel's edge: the drawn shoe at most %.2f cm into the deck, toe step at most %.2f cm per 0.5 cm of slide\n", -worst, worstStep);
    CHECK(worst > -0.5f);        // was 5.2 cm inside
    CHECK(worstStep < 1.5f);     // went 1.45 cm per 0.5 cm (2.9 per cm) once carried
}


// 2026-12-10 (owner: more roll for a foot on the deck): a seated foot rolls up to 30 deg, riding on its edge: the
// lowest point of its sole's edges is on the deck's surface (never into it, never floating), and 8 deg plays as before
TEST(feet_seated_roll_rides_on_the_edge) {
    const AutoSetup a = MakeAuto();
    if (!a.ok) return;
    const BoardPose deck = a.DeckUnder(0, 0.5f);
    const int lf = a.rig.foot[0];
    std::printf("seated roll: seat target %.2f\n", SeatTarget(SoleGapOverDeck(a.base.data(), a.rig, 0, deck)));
    auto pose = [&](float roll, bool autoSeat) {
        BoardFeet f;
        f.autoSeat = autoSeat;
        f.placed[0] = true;
        f.roll[0] = roll;
        std::vector<FTr> cs = a.base;
        ApplyBoardFeet(cs.data(), a.n, a.rig, f, &deck);
        return cs;
    };
    auto deg = [](Quat x, Quat y) { return 2.f * std::acos(std::fmin(1.f, std::fabs(QDot(x, y)))) * 57.29578f; };
    const auto p0 = pose(0.f, false), p8 = pose(8.f, false), p30 = pose(30.f, false), pm30 = pose(-30.f, false), p60 = pose(60.f, false);
    const float e0 = SoleEdgeOverDeck(p0.data(), a.rig, 0, deck), e8 = SoleEdgeOverDeck(p8.data(), a.rig, 0, deck);
    const float e30 = SoleEdgeOverDeck(p30.data(), a.rig, 0, deck), em30 = SoleEdgeOverDeck(pm30.data(), a.rig, 0, deck);
    std::printf("seated roll: lowest sole edge %+.2f (0 deg) %+.2f (8) %+.2f (30) %+.2f (-30) cm over the deck; foot turned %.1f / %.1f deg\n",
                e0, e8, e30, em30, deg(TrQ(p0[lf]), TrQ(p30[lf])), deg(TrQ(p0[lf]), TrQ(pm30[lf])));
    CHECK(deg(TrQ(p0[lf]), TrQ(p30[lf])) > 25.f && deg(TrQ(p0[lf]), TrQ(pm30[lf])) > 25.f);   // it really rolls that far
    CHECK(std::fabs(e30) < 0.05f && std::fabs(em30) < 0.05f);                                  // on its edge, on the deck
    std::printf("seated roll 60 vs 30: %.4f deg, %.4f cm\n", deg(TrQ(p30[lf]), TrQ(p60[lf])), Dist(p30[lf], p60[lf]));
    CHECK(deg(TrQ(p30[lf]), TrQ(p60[lf])) < 0.1f && Dist(p30[lf], p60[lf]) < 0.01f);           // held at 30 on the deck (acos noise)
    CHECK(RollEdgeWeight(8.f) == 0.f && RollEdgeWeight(-12.f) == 1.f && RollEdgeWeight(10.f) == 0.5f);
    // the automatic seating (FeetFollowGame kinds) gives the same seated foot
    const auto q30 = pose(30.f, true);
    std::printf("seated roll, automatic seating: lowest edge %+.2f cm, %.3f cm from the plain snap\n", SoleEdgeOverDeck(q30.data(), a.rig, 0, deck), Dist(q30[lf], p30[lf]));
}

// 2026-12-10 (owner, KickFlip_7: "the rise as low as the skeleton allows"): a foot may be lowered down to -80 cm; a rise
// the leg cannot reach stops with the leg straight (the ankle never further from the hip than the leg is long)
TEST(feet_rise_goes_down_to_the_legs_reach) {
    CHECK(kFootRiseMin == -80.f);
    std::string err;
    Clip ok, bad;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"x","trigger":{"states":["Manual"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"rise":-80}}})", "x", ok, err));
    CHECK(ok.boardFeet.rise[0] == -80.f);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"x","trigger":{"states":["Manual"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"rise":-81}}})", "x", bad, err));
    // no deck (a foot in the air): lowered along its sole's normal until the leg is straight
    const auto par = RefParents();
    const int n = (int)par.size();
    const PelvisRig rig = BuildPelvisRig(RefNames(), par.data(), n);
    const std::vector<FTr> base = Bent();
    const FTr &T0 = base[rig.thigh[0]], &K0 = base[rig.calf[0]], &F0 = base[rig.foot[0]];
    const float legLen = Dist(T0, K0) + Dist(K0, F0);
    float prev = -1.f;
    for (const float rise : {-5.f, -20.f, -40.f, -80.f}) {
        BoardFeet f;
        f.rise[0] = rise;
        std::vector<FTr> cs = base;
        CHECK(ApplyBoardFeet(cs.data(), n, rig, f, nullptr));
        const float hipAnkle = Dist(cs[rig.thigh[0]], cs[rig.foot[0]]), shin = Dist(cs[rig.calf[0]], cs[rig.foot[0]]);
        std::printf("rise %.0f, no deck: hip-ankle %.2f cm (leg %.2f), shin %.2f (was %.2f)\n", rise, hipAnkle, legLen, shin, Dist(K0, F0));
        CHECK(hipAnkle <= legLen + 0.05f);                 // never past the leg's length
        CHECK_NEAR(shin, Dist(K0, F0), 0.05);              // the shin keeps its length
        CHECK(hipAnkle >= prev - 0.01f);                   // lower asks, never less far
        prev = hipAnkle;
    }
}
