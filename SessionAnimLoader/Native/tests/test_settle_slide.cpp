// 2026-12-07 (owner, a new Manual: the front foot slid about 17 cm on the board twisted the shin in game until Feet snap
// the board was unticked and ticked again): at the end of a board gesture, a held Manual keeps the slide as leg keys and
// the foot stays attached ("on": true), the pose unchanged. Grinds are not changed.
#include "check.h"
#include "../src/board.h"
#include "../src/figure.h"
#include "../src/skeleton.h"
#include "../src/trick.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace {
const std::string kDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
std::string ReadFile(const std::string& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
// the real recording of this PC's game (false without it: the test is skipped)
bool OpenMove(EditorDoc& d, uint32_t state, const char* trick) {
    FigureVariant v; v.state = state; if (trick) v.trick = trick;
    const std::string skel = ReadFile(kDir + "_skeleton.json"), fig = ReadFile(kDir + "_figures/" + FigureKey(v) + ".json");
    std::string err;
    if (skel.empty() || fig.empty() || !d.LoadSkeleton(skel, err) || !d.LoadFigure(fig, v, err)) return false;
    d.NewClip(v);
    BoardPose deck;
    return d.BoardAt(d.HeldViewTime(), deck);
}
int Bone(const EditorDoc& d, const char* n) { const auto& v = d.skeleton().names; for (int i = 0; i < (int)v.size(); i++) if (v[i] == n) return i; return -1; }
float Dist(const FTr& a, const FTr& b) { return std::sqrt((a.px - b.px) * (a.px - b.px) + (a.py - b.py) * (a.py - b.py) + (a.pz - b.pz) * (a.pz - b.pz)); }
// slides the left (front) foot by cm along the deck's length, as the arrow does
bool Slide(EditorDoc& d, float cm, float t) {
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    BoardPose deck;
    if (!d.BoardAt(t, deck)) return false;
    float along[3] = {1.f, 0.f, 0.f};
    QRotVec(deck.q, along[0], along[1], along[2]);
    const int f = Bone(d, "AMXX_L_Foot");
    const float target[3] = {cs[f].px + along[0] * cm, cs[f].py + along[1] * cm, cs[f].pz + along[2] * cm};
    return d.BoardFootTo(0, target, t);
}
}   // namespace

TEST(manual_board_slide_settles_into_leg_keys) {
    EditorDoc d;
    if (!OpenMove(d, ST_Manual, nullptr)) return;
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    CHECK(d.IsHold());
    CHECK(Slide(d, 12.f, t));
    CHECK(std::fabs(d.clip().boardFeet.slide[0][0]) + std::fabs(d.clip().boardFeet.slide[0][1]) > 5.f);
    std::vector<FTr> before, after;
    d.ComponentPose(t, before, false);
    CHECK(d.SettleBoardSlide(0, t));
    d.ComponentPose(t, after, false);
    const int f = Bone(d, "AMXX_L_Foot"), c = Bone(d, "AMXX_L_Calf");
    std::printf("manual slide settled: foot moved %.2f cm, knee %.2f cm\n", Dist(before[f], after[f]), Dist(before[c], after[c]));
    CHECK(Dist(before[f], after[f]) < 1.f);
    CHECK(Dist(before[c], after[c]) < 2.f);
    const BoardFeet& b = d.clip().boardFeet;
    CHECK(b.placed[0] && b.slide[0][0] == 0.f && b.slide[0][1] == 0.f && b.turn[0] == 0.f && b.Side(0));
    bool keyed = false;
    for (const Track& tr : d.clip().tracks) keyed = keyed || tr.bone == "AMXX_L_Thigh";
    CHECK(keyed);
    std::string err;
    CHECK(d.SaveText(err).find("\"on\": true") != std::string::npos);
    // a small touch afterwards stays a board setting (the snap does it well)
    CHECK(Slide(d, 0.5f, t));
    CHECK(!d.SettleBoardSlide(0, t));
}

TEST(grind_board_slide_is_not_settled) {
    EditorDoc d;
    if (!OpenMove(d, ST_Grind, "BS_Smith")) return;
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    CHECK(Slide(d, 8.f, t));
    CHECK(!d.SettleBoardSlide(0, t));
    CHECK(std::fabs(d.clip().boardFeet.slide[0][0]) + std::fabs(d.clip().boardFeet.slide[0][1]) > 3.f);
}

// owner: at every move the toes bent a little more (the snap's toe bend was kept as a key, then bent again)
TEST(manual_repeated_board_slides_do_not_bend_the_toes_more) {
    EditorDoc d;
    if (!OpenMove(d, ST_Manual, nullptr)) return;
    const float t = d.HeldViewTime();
    d.SetEditTime(t);
    const int f = Bone(d, "AMXX_L_Foot"), toe = Bone(d, "AMXX_L_Toe0");
    auto toeBend = [&]() {
        std::vector<FTr> cs;
        d.ComponentPose(t, cs, false);
        const Quat l = QNorm(QMul(QInv(TrQ(cs[f])), TrQ(cs[toe])));
        return 2.f * std::acos(std::fmin(1.f, std::fabs(l.w))) * 57.29578f;
    };
    CHECK(Slide(d, 6.f, t));
    d.SettleBoardSlide(0, t);
    const float first = toeBend();
    float worst = 0.f;
    for (int i = 0; i < 4; i++) {   // back and forth: the same two places again and again
        CHECK(Slide(d, i % 2 ? 6.f : -6.f, t));
        d.SettleBoardSlide(0, t);
        if (i % 2) worst = std::fmax(worst, std::fabs(toeBend() - first));
    }
    std::printf("manual repeated slides: toe bend %.2f deg, drift back at the same place %.2f deg\n", first, worst);
    CHECK(worst < 1.f);
}
