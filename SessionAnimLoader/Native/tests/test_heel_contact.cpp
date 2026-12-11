// 2026-12-11 (owner: the heel ring bends the sole on its tip and the tip stays on the deck): the heel / toe lift on a foot
// that is not fully seated never takes the sole deeper into the deck, has no step as the seat weight or the lift moves,
// and leaves the toes straight off the deck. On the owner's Manual recording (the game's pose and its deck); SKIPPED
// without the installed skeleton and recording.
#include "check.h"
#include "../src/board.h"
#include "../src/figure.h"
#include "../src/pelvis.h"
#include "../src/player.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {
const std::string kHeelDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadHeel(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
struct HeelSetup {
    bool ok = false;
    std::vector<FTr> game;
    PelvisRig rig;
    BoardPose deck;
    int n = 0;
    std::vector<std::string> names;
    std::vector<int> parents;
    std::vector<float> refPos;
    // heel, ball and tip of the left shoe: points of the game's sole, carried by the foot and toe bones
    void Points(const std::vector<FTr>& cs, float out[3][3]) const {
        const FTr &F = game[rig.foot[0]], &T = game[rig.toe[0]], &K = game[rig.calf[0]];
        float sN[3] = {1.f, 0.f, 0.f};
        QRotVec(TrQ(F), sN[0], sN[1], sN[2]);
        if (sN[0] * (K.px - F.px) + sN[1] * (K.py - F.py) + sN[2] * (K.pz - F.pz) < 0.f) for (float& v : sN) v = -v;
        const float h = (F.px - T.px) * sN[0] + (F.py - T.py) * sN[1] + (F.pz - T.pz) * sN[2];
        const float H[3] = {F.px - sN[0] * h, F.py - sN[1] * h, F.pz - sN[2] * h}, B[3] = {T.px, T.py, T.pz};
        float tip[3], l = 0.f;
        for (int k = 0; k < 3; k++) { tip[k] = B[k] - H[k]; l += tip[k] * tip[k]; }
        for (int k = 0; k < 3; k++) tip[k] = B[k] + tip[k] / std::sqrt(l) * 9.4f;
        auto carry = [&](int bone, const float p[3], float o[3]) {
            float v[3] = {p[0] - game[bone].px, p[1] - game[bone].py, p[2] - game[bone].pz};
            QRotVec(QInv(TrQ(game[bone])), v[0], v[1], v[2]);
            QRotVec(TrQ(cs[bone]), v[0], v[1], v[2]);
            o[0] = cs[bone].px + v[0]; o[1] = cs[bone].py + v[1]; o[2] = cs[bone].pz + v[2];
        };
        carry(rig.foot[0], H, out[0]);
        carry(rig.toe[0], B, out[1]);
        carry(rig.toe[0], tip, out[2]);
    }
    float Gap(const float p[3]) const {   // cm over the surface the feet seat on
        float v[3] = {p[0] - deck.p[0], p[1] - deck.p[1], p[2] - deck.p[2]};
        QRotVec(QInv(deck.q), v[0], v[1], v[2]);
        return v[2] - (kDeckTopOverFlipper + kSoleOverDeck + DeckKick(v[0]));
    }
    float ToeBend(const std::vector<FTr>& cs) const {   // degrees from the game's own foot -> toe
        const Quat a = QMul(QInv(TrQ(cs[rig.foot[0]])), TrQ(cs[rig.toe[0]])), b = QMul(QInv(TrQ(game[rig.foot[0]])), TrQ(game[rig.toe[0]]));
        const float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
        return 2.f * std::acos(d > 1.f ? 1.f : d) * 57.29578f;
    }
    std::vector<FTr> Place(float w, float lift, float rise = 0.f, float roll = 0.f, float trust = 1.f, float slideY = 2.f, float slideZ = 0.f) const {
        BoardFeet f;
        f.autoSeat = true;
        f.slide[0][0] = slideY;
        f.slide[0][1] = slideZ;
        f.lift[0] = lift;
        f.rise[0] = rise;
        f.roll[0] = roll;
        f.seatW[0] = w;
        f.trust[0] = trust;
        std::vector<FTr> cs = game;
        ApplyBoardFeet(cs.data(), n, rig, f, &deck);
        return cs;
    }
    bool OverDeck(const float p[3]) const {   // inside the deck's rounded outline
        float v[3] = {p[0] - deck.p[0], p[1] - deck.p[1], p[2] - deck.p[2]};
        QRotVec(QInv(deck.q), v[0], v[1], v[2]);
        const float halfW = 10.25f, flatL = 39.75f - halfW, x = std::fabs(v[0]), y = std::fabs(v[1]);
        return x <= flatL ? y <= halfW : (x - flatL) * (x - flatL) + y * y <= halfW * halfW;
    }
    bool BallOverDeck(float w) const { float p[3][3]; Points(Place(w, 0.f), p); return OverDeck(p[1]); }
    // the lowest point of the sole from the ball to the tip that has deck under it (past the edge there is nothing to enter)
    float TipGap(const std::vector<FTr>& cs) const {
        float p[3][3], low = 1e9f;
        Points(cs, p);
        for (int i = 0; i <= 100; i++) {
            float q[3];
            for (int k = 0; k < 3; k++) q[k] = p[1][k] + (p[2][k] - p[1][k]) * (i / 100.f);
            if (OverDeck(q)) low = std::min(low, Gap(q));
        }
        return low;
    }
    float Step(const std::vector<FTr>& a, const std::vector<FTr>& b) const {
        float p[3][3], q[3][3], worst = 0.f;
        Points(a, p);
        Points(b, q);
        for (int i = 0; i < 3; i++) {
            float s = 0.f;
            for (int k = 0; k < 3; k++) s += (p[i][k] - q[i][k]) * (p[i][k] - q[i][k]);
            worst = std::max(worst, std::sqrt(s));
        }
        return worst;
    }
};
// one of the sole's edge points (ball and heel, both sides) is over the deck: SoleEdgeOverDeck measured something
bool EdgeOverDeck(const HeelSetup& a, const std::vector<FTr>& cs) {
    float pts[kBoardSolidPoints][3], rad[kBoardSolidPoints];
    if (BoardSolidPoints(cs.data(), a.rig, 0, pts, rad) < 7) return false;
    for (int i = 3; i <= 6; i++) if (a.OverDeck(pts[i])) return true;
    return false;
}
HeelSetup MakeHeel() {
    HeelSetup a;
    std::string skel, fig, err;
    FigureVariant v;
    v.state = ST_Manual;
    if (!ReadHeel(kHeelDir + "_skeleton.json", skel) || !ReadHeel(kHeelDir + "_figures/" + FigureKey(v) + ".json", fig)) return a;
    EditorDoc d;
    if (!d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return a;
    d.NewClip(v);
    const float t = d.HeldViewTime();
    d.ComponentPose(t, a.game, false);
    if (!d.BoardAt(t, a.deck)) return a;
    a.n = (int)d.skeleton().names.size();
    a.rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), a.n);
    a.names = d.skeleton().names; a.parents = d.skeleton().parents; a.refPos = d.skeleton().refPos;
    a.ok = a.rig.Ok() && (int)a.game.size() == a.n && a.rig.toe[0] >= 0;
    return a;
}
}

TEST(heel_lift_never_takes_the_tip_into_the_deck) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel tip (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f;
    for (const float w : {0.f, 0.25f, 0.5f, 0.75f, 1.f}) {
        const float flat = a.TipGap(a.Place(w, 0.f));
        for (const float lift : {10.f, 25.f, 40.f, 55.f}) {
            // no deeper than a seated heel-up (its toe cap and its small drop), or than the flat sole already is
            const float allowed = std::min(flat, -kTipSoleRise - kTipHeelUpDrop);
            const float got = a.TipGap(a.Place(w, lift));
            CHECK(flat < 1e8f && got < 1e8f);   // the front of the sole is over the deck: something was measured
            if (allowed - got > 0.3f) std::printf("  w %.2f lift %.0f: flat %+.2f, allowed %+.2f, got %+.2f\n", w, lift, flat, allowed, got);
            worst = std::max(worst, allowed - got);
        }
    }
    std::printf("heel up: the tip goes at most %.2f cm under what is allowed\n", worst);
    CHECK(worst < 0.3f);
}

TEST(heel_lift_has_no_step_as_the_seat_weight_moves) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel seat weight (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f, at = 0.f;
    CHECK(a.BallOverDeck(1.f));   // the foot the sweep seats is over the deck
    for (const float rise : {0.f, 3.f}) for (const float roll : {0.f, 20.f}) {
        std::vector<FTr> prev = a.Place(0.f, 40.f, rise, roll);
        CHECK(a.Step(prev, a.Place(1.f, 40.f, rise, roll)) > 0.5f);   // the seat weight changes this pose: the sweep tests something
        for (int i = 1; i <= 500; i++) {
            const std::vector<FTr> now = a.Place(i / 500.f, 40.f, rise, roll);
            const float s = a.Step(prev, now);
            if (s > worst) { worst = s; at = i / 500.f; }
            prev = now;
        }
    }
    std::printf("heel up, seat weight 0 -> 1 in 0.002 steps: biggest step %.3f cm at %.3f\n", worst, at);
    CHECK(worst < 0.15f);
}

TEST(heel_ring_has_no_step) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel ring (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f;
    CHECK(a.BallOverDeck(1.f));   // the ring is turned on a foot that is over the deck
    for (const float w : {0.f, 0.5f, 0.9f}) {
        std::vector<FTr> prev = a.Place(w, 1.f);
        CHECK(a.Step(prev, a.Place(w, 60.f)) > 2.f);   // the ring moves the shoe
        for (float lift = 1.5f; lift <= 60.f; lift += 0.5f) {
            const std::vector<FTr> now = a.Place(w, lift);
            worst = std::max(worst, a.Step(prev, now));
            prev = now;
        }
    }
    std::printf("heel ring in 0.5 deg steps: biggest step %.3f cm\n", worst);
    CHECK(worst < 0.6f);
}

TEST(heel_lift_leaves_the_toes_straight_off_the_deck) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel toes off the deck (no skeleton or Manual recording)\n"); return; }
    // the owner's slide off the side (Manual_RGS_regular): the game's foot stays on the deck, so it counts as seated
    const std::vector<FTr> off = a.Place(1.f, 40.79f, 0.f, 0.f, 1.f, 23.9f, -3.2f);
    std::printf("foot slid off the side, heel up: toes bent %.1f deg\n", a.ToeBend(off));
    float p[3][3];
    a.Points(off, p);
    CHECK(!a.OverDeck(p[1]) && !a.OverDeck(p[2]));                          // ball and tip are off the deck
    CHECK(a.ToeBend(a.Place(1.f, 40.79f)) > 10.f);                          // and the same foot on it bends them
    CHECK(a.ToeBend(off) < 2.f);
}

TEST(heel_lift_without_a_deck_to_touch_is_the_one_in_the_air) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel without a deck (no skeleton or Manual recording)\n"); return; }
    const std::vector<FTr> flat = a.Place(0.f, 0.f, 0.f, 0.f, 0.f), up = a.Place(0.f, 40.f, 0.f, 0.f, 0.f);
    const int ft = a.rig.foot[0];
    CHECK(a.Step(up, a.Place(0.f, 40.f, 0.f, 0.f, 1.f)) > 2.f);   // a deck that can be touched changes this pose
    CHECK(a.ToeBend(up) - a.ToeBend(flat) < 0.5f);
    CHECK(std::fabs(up[ft].px - flat[ft].px) + std::fabs(up[ft].py - flat[ft].py) + std::fabs(up[ft].pz - flat[ft].pz) < 0.05f);
}

TEST(heel_lift_on_a_rolled_foot_keeps_its_edge) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel rolled edge (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f;
    for (const float w : {0.5f, 0.75f, 0.9f}) for (const float lift : {20.f, 40.f}) {
        auto edge = [&](float at, float l) { const std::vector<FTr> cs = a.Place(at, l, 0.f, 20.f); CHECK(EdgeOverDeck(a, cs)); return SoleEdgeOverDeck(cs.data(), a.rig, 0, a.deck); };
        const float got = edge(w, lift), allowed = std::min(edge(1.f, lift), edge(w, 0.f));
        if (allowed - got > 0.3f) std::printf("  w %.2f lift %.0f: edge %+.2f, seated %+.2f, flat %+.2f\n", w, lift, got, edge(1.f, lift), edge(w, 0.f));
        worst = std::max(worst, allowed - got);
    }
    std::printf("heel up on a rolled foot: the sole's edge goes at most %.2f cm under what is allowed\n", worst);
    CHECK(worst < 0.3f);
}

TEST(toes_up_never_takes_the_heel_into_the_deck) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED toes up (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f;
    for (const float w : {0.f, 0.25f, 0.5f, 0.75f}) {
        auto heel = [&](float l) { float p[3][3]; a.Points(a.Place(w, l), p); CHECK(a.OverDeck(p[0])); return a.OverDeck(p[0]) ? a.Gap(p[0]) : 1e9f; };
        const float flat = heel(0.f);
        for (const float lift : {-10.f, -30.f}) worst = std::max(worst, std::min(flat, 0.f) - heel(lift));
    }
    std::printf("toes up: the heel goes at most %.2f cm under what is allowed\n", worst);
    CHECK(worst < 0.3f);
}

TEST(heel_lift_has_no_step_as_the_deck_comes_to_be_touched) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel deck trust (no skeleton or Manual recording)\n"); return; }
    float worst = 0.f;
    std::vector<FTr> prev = a.Place(0.f, 40.f, 0.f, 0.f, 0.f);
    CHECK(a.Step(prev, a.Place(0.f, 40.f, 0.f, 0.f, 1.f)) > 2.f);   // the trust changes this pose
    for (int i = 1; i <= 500; i++) {   // BoardFeet::trust, smoothed by the player and the Studio at a trick's landing
        const std::vector<FTr> now = a.Place(0.f, 40.f, 0.f, 0.f, i / 500.f);
        worst = std::max(worst, a.Step(prev, now));
        prev = now;
    }
    std::printf("heel up, the deck's trust 0 -> 1 in 0.002 steps: biggest step %.3f cm\n", worst);
    CHECK(worst < 0.1f);
}

// 2026-12-11 (review): with the heel up, the point that may touch the deck went from the tip to the ball in one go when the
// tip left a deck the ball was already off (8 cm for 0.005 cm of slide). A jump keeps its size however finely it is
// sampled, a slope shrinks: each coarse step over 0.25 cm is sampled again 10 times finer.
TEST(heel_lift_has_no_jump_as_the_foot_leaves_the_deck) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED heel edge crossing (no skeleton or Manual recording)\n"); return; }
    int tipLastOff = 0;   // times the tip left the deck after the ball (the case that jumped)
    float worst = 0.f, wTurn = 0.f, wSeat = 0.f, wSlide = 0.f;
    int wAxis = 0;
    for (const float turn : {0.f, 45.f, 90.f, -45.f, -90.f}) for (const float w : {0.f, 0.5f, 0.75f}) for (int axis = 0; axis < 2; axis++) {
        auto place = [&](float s) {
            BoardFeet f;
            f.autoSeat = true;
            f.slide[0][0] = axis == 0 ? s : 2.f;
            f.slide[0][1] = axis == 1 ? s : 0.f;
            f.turn[0] = turn;
            f.lift[0] = 40.f;
            f.seatW[0] = w;
            f.trust[0] = 1.f;
            std::vector<FTr> cs = a.game;
            ApplyBoardFeet(cs.data(), a.n, a.rig, f, &a.deck);
            return cs;
        };
        std::vector<FTr> prev = place(-45.f);
        bool tipWasOver = false;
        for (int i = 1; i <= 1800; i++) {
            const float s = -45.f + i * 0.05f;
            const std::vector<FTr> now = place(s);
            float p[3][3];
            a.Points(now, p);
            if (tipWasOver != a.OverDeck(p[2]) && !a.OverDeck(p[1])) tipLastOff++;
            tipWasOver = a.OverDeck(p[2]);
            if (a.Step(prev, now) > 0.25f) {
                std::vector<FTr> from = prev;
                for (int k = 1; k <= 10; k++) {
                    const std::vector<FTr> to = k == 10 ? now : place(s - 0.05f + k * 0.005f);
                    const float st = a.Step(from, to);
                    if (st > worst) { worst = st; wTurn = turn; wSeat = w; wSlide = s; wAxis = axis; }
                    from = to;
                }
            }
            prev = now;
        }
    }
    std::printf("heel up across the deck's edge (%d tip-last crossings): biggest step per 0.005 cm of slide %.3f cm (turn %.0f, seat %.2f, slide%d %.2f)\n",
                tipLastOff, worst, wTurn, wSeat, wAxis, wSlide);
    CHECK(tipLastOff > 0);   // the sweep did meet the case it is about
    CHECK(worst < 0.1f);
}

// 2026-12-11 (review): in the mod the deck comes to be touched at a trick's landing marker, and a raised heel then pivots
// toward the tip. BoardFeet::trust is smoothed over kSeatBlendS as the seat weight is (Player::trustW_): without that the
// foot goes most of the way in one frame.
TEST(heel_player_brings_the_deck_in_gradually_at_the_landing_marker) {
    const HeelSetup a = MakeHeel();
    if (!a.ok) { std::printf("SKIPPED player deck trust (no skeleton or Manual recording)\n"); return; }
    std::vector<bool> isLeg(a.n);
    for (int i = 0; i < a.n; i++) isLeg[i] = IsLegBone(a.names[i]);
    auto pl = std::make_unique<Player>();
    pl->SetRig(a.parents.data(), a.n, BuildMirrorMap(a.names, a.parents, a.refPos));
    pl->SetRefPositions(a.refPos);
    pl->SetLegBones(isLeg);
    pl->SetPelvisRig(a.rig);
    std::string err;
    Clip c;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"t","trigger":{"states":["Trick"]},"play":{"duration":1,"loop":false,"legsAfterCatch":true},"tracks":{},"boardFeet":{"left":{"slide":[2,0],"lift":40}}})", "t", c, err));
    c.blendIn = 0.01f;
    c.markers.ok = true;
    c.markers.air = 0.1f; c.markers.catchT = 0.3f; c.markers.land = 0.5f; c.markers.ground = 0.6f;
    CHECK(BindClip(c, a.names, err));
    ClipSet set;
    set.clips.push_back(c);
    set.generation = 1;
    std::vector<FTr> cs, prev;
    float step = 0.f, total = 0.f;
    const int ft = a.rig.foot[0];
    for (int f = 0; f < 40; f++) {   // in the air, then from frame 12 the game says the board has landed
        GameState g{false, false, false, false, 0.5f};
        g.kickflip = true; g.popSerial = 1; g.trickPhase = f < 12 ? 1 : 4;
        g.boardOk = true;
        g.board = a.deck;
        cs = a.game;
        pl->Apply(cs.data(), a.n, &set, g, 1.f / 60.f);
        cs = a.game;
        pl->PostApply(cs.data(), a.n);
        if (f >= 12) {
            const float s = a.Step(prev, cs);
            step = std::max(step, s);
            total += s;
        }
        prev = cs;
    }
    std::printf("player at the landing marker, heel up: the shoe moves %.2f cm in all, %.2f cm at most in one frame\n", total, step);
    CHECK(total > 4.f);              // the deck does change the pose here
    CHECK(step < 0.35f * total);     // over 6 frames, not in one
}
