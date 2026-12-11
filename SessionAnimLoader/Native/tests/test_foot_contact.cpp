// 2026-12-11 (owner, Manual_RGS_regular: a foot visibly off the deck, the Studio still calling it seated): the Studio's
// contact of a foot is judged on the pose being edited, not on the game's own foot. Needs the installed skeleton and
// the Manual recording (SKIPPED without them). The clip is written here (the owner's values), so it does not move.
#include "check.h"
#include "../src/figure.h"
#include "../../../SessionStudio/model/board_mesh.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <cstdio>
#include <string>

namespace {
const std::string kContactDir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
bool ReadContact(const std::string& p, std::string& o) { FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return false; char b[65536]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) o.append(b, k); std::fclose(f); return true; }
bool OpenManual(EditorDoc& d, const char* boardFeet) {
    const std::string text = std::string(R"({"format":"sanim","version":1,"name":"contact","enabled":true,
        "trigger":{"states":["Manual"],"stances":["normal"],"feet":"regular","priority":0},
        "play":{"drive":"time","duration":3,"loop":true,"hold":true},"blend":{"in":0.25,"out":0.3},"mode":"additive",
        "mirrorForGoofy":false,"tracks":{},"boardFeet":)") + boardFeet + "}";
    std::string skel, fig, err;
    if (!ReadContact(kContactDir + "_skeleton.json", skel) || !d.LoadSkeleton(skel, err) || !d.OpenClip(text, "contact.sanim", err)) return false;
    const FigureVariant v = VariantOfClip(d.clip());
    return ReadContact(kContactDir + "_figures/" + FigureKey(v) + ".json", fig) && d.LoadFigure(fig, v, err) && d.OpenClip(text, "contact.sanim", err);
}
}

TEST(foot_off_the_deck_is_not_called_seated) {
    // the left foot slid 24 cm off the side with its heel up: the game's own foot is still on the deck
    EditorDoc off;
    if (!OpenManual(off, R"({"left":{"knee":-31,"slide":[23.9,-3.2],"turn":24.43,"lift":40.79},"right":{"slide":[-0.4,-5.7],"roll":-8}})")) {
        std::printf("SKIPPED foot contact (no skeleton or Manual recording)\n");
        return;
    }
    using FC = EditorDoc::FootContact;
    CHECK(off.BoardFootContact(0, 1.5f) != FC::Seated);
    CHECK(off.BoardFootContact(0, 1.5f) != FC::OnTop);
    CHECK(off.BoardFootContact(1, 1.5f) == FC::Seated);   // the right foot is on the deck: unchanged
    // the same heel lift without the slide: on the deck, seated by the game
    EditorDoc on;
    CHECK(OpenManual(on, R"({"left":{"lift":40.79}})"));
    CHECK(on.BoardFootContact(0, 1.5f) == FC::Seated);
    // and a flat, untouched shoe
    EditorDoc flat;
    CHECK(OpenManual(flat, R"({"left":{"turn":5}})"));
    CHECK(flat.BoardFootContact(0, 1.5f) == FC::Seated);
}

// 2026-12-11 (review): a foot the GAME has on the deck was never collided, wherever the edited foot was: from the pose
// above (off the deck), 20 more degrees of heel put the shoe 2.3 cm into the board. Such a foot is now stopped when its
// sole goes under the deck or its shin into it, and left free everywhere on the deck.
namespace {
const char* kOffDeck = R"({"left":{"knee":-31,"slide":[23.9,-3.2],"turn":24.43,"lift":40.79},"right":{"slide":[-0.4,-5.7],"roll":-8}})";
float Depth(const EditorDoc& d, int side) {   // the shoe and shin in the board, cm (the pose as drawn)
    std::vector<FTr> cs;
    d.ComponentPose(1.5f, cs, false);
    BoardPose b;
    if ((int)cs.size() != d.BoneCount() || !d.BoardAt(1.5f, b)) return -1.f;
    const PelvisRig rig = BuildPelvisRig(d.skeleton().names, d.skeleton().parents.data(), d.BoneCount());
    return BoardPenetration(cs.data(), rig, side, b, 0.f, false);
}
}

TEST(foot_off_the_deck_is_stopped_at_the_board_even_with_the_game_foot_on_it) {
    EditorDoc d;
    if (!OpenManual(d, kOffDeck)) { std::printf("SKIPPED seated collider (no skeleton or Manual recording)\n"); return; }
    // the case is real: with the collider off, the same step goes well into the board
    EditorDoc open = d;
    open.footCollide = false;
    open.BoardFootLiftBy(0, 20.f, 1.5f);
    CHECK(Depth(open, 0) > 1.5f);
    const float before = Depth(d, 0);
    CHECK(before >= 0.f && before < 0.3f);
    d.TakeBoardBlock();
    d.BoardFootLiftBy(0, 20.f, 1.5f);
    CHECK(d.TakeBoardBlock());
    std::printf("heel ring on a foot off the deck: in the board %.2f cm without the collider, %.2f with it\n", Depth(open, 0), Depth(d, 0));
    CHECK(Depth(d, 0) < 1.f);
}

TEST(foot_on_the_deck_keeps_its_slides_and_rings) {
    EditorDoc base;
    if (!OpenManual(base, R"({"left":{"turn":5},"right":{"slide":[-0.4,-5.7],"roll":-8}})")) { std::printf("SKIPPED seated freedom (no skeleton or Manual recording)\n"); return; }
    CHECK(base.BoardFootContact(0, 1.5f) == EditorDoc::FootContact::Seated);
    int moves = 0, same = 0;
    for (int side = 0; side < 2; side++) for (int kind = 0; kind < 4; kind++) for (const float v : {-30.f, -15.f, 15.f, 30.f}) {
        auto act = [&](EditorDoc& e) {
            if (kind == 0) e.BoardFootTurnBy(side, v, 1.5f);
            else if (kind == 1) e.BoardFootLiftBy(side, v, 1.5f);
            else if (kind == 2) e.BoardFootRollBy(side, v, 1.5f);
            else {   // the ankle dragged along the deck, as far as v / 3 cm each way
                BoardPose b;
                std::vector<FTr> cs;
                e.ComponentPose(1.5f, cs, false);
                if (!e.BoardAt(1.5f, b)) return;
                const PelvisRig rig = BuildPelvisRig(e.skeleton().names, e.skeleton().parents.data(), e.BoneCount());
                float along[3] = {v > -20.f && v < 20.f ? v / 3.f : 0.f, v > -20.f && v < 20.f ? 0.f : v / 6.f, 0.f};
                QRotVec(b.q, along[0], along[1], along[2]);
                const int f = rig.foot[side];
                const float target[3] = {cs[f].px + along[0], cs[f].py + along[1], cs[f].pz + along[2]};
                e.BoardFootTo(side, target, 1.5f);
            }
        };
        EditorDoc with = base, without = base;
        without.footCollide = false;
        act(with);
        act(without);
        const BoardFeet a = with.FeetAt(1.5f), b = without.FeetAt(1.5f);
        const float diff = std::fabs(a.turn[side] - b.turn[side]) + std::fabs(a.lift[side] - b.lift[side]) + std::fabs(a.roll[side] - b.roll[side]) +
                           std::fabs(a.slide[side][0] - b.slide[side][0]) + std::fabs(a.slide[side][1] - b.slide[side][1]);
        moves++;
        if (diff < 0.05f) same++;
        else std::printf("  side %d kind %d by %.0f: stopped %.2f short\n", side, kind, v, diff);
    }
    std::printf("foot on the deck: %d of %d moves go as far as without the collider\n", same, moves);
    CHECK(same == moves);
}

TEST(collider_tip_point_is_left_out_only_for_a_heel_raised_on_the_deck) {
    BoardFeet from, to;
    to.lift[0] = 30.f;   // heel up, nothing else
    CHECK(!ColliderTip(from, to, 0, 0.2f, 1.f));
    CHECK(!ColliderTip(from, to, 0, 0.8f, 1.f));
    CHECK(ColliderTip(from, to, 0, -1.f, 1.f));    // no seat weight: no automatic seating here
    CHECK(ColliderTip(from, to, 0, 0.2f, 0.2f));   // a deck that cannot be touched: the toes do not bend on it
    BoardFeet up = from;
    up.lift[0] = -30.f;   // toes up: the tip is the point that can hit something
    CHECK(ColliderTip(from, up, 0, 0.2f, 1.f));
    BoardFeet moved = to;
    moved.slide[0][0] = 2.f;   // not the heel ring alone
    CHECK(ColliderTip(from, moved, 0, 0.2f, 1.f));
}

// 2026-12-11 (review): a linked landing starts from the seat weights its trick ended with, but took the deck's trust for
// whole at once. The recording's landing marker is moved two frames before the ground, so the deck has only just come to
// be touched when the trick ends: with a raised heel, the first image of the landing must still be the trick's last one.
TEST(linked_landing_starts_with_the_deck_trust_its_trick_ended_with) {
    const FigureVariant kT{ST_Trick, "KickFlip", STANCE_Normal, false}, kL{ST_Landing, "KickFlip", STANCE_Normal, false};
    std::string skel, fig, err;
    FigureRec rec;
    if (!ReadContact(kContactDir + "_skeleton.json", skel) || !ReadContact(kContactDir + "_figures/" + FigureKey(kT) + ".json", fig) || !ParseFigure(fig, rec, err)) {
        std::printf("SKIPPED linked trust (no skeleton or KickFlip recording)\n");
        return;
    }
    size_t g = 0;
    while (g < rec.phases.size() && rec.phases[g] != 5) g++;
    if (g < 3 || g >= rec.phases.size()) { std::printf("SKIPPED linked trust (no ground in the recording)\n"); return; }
    for (size_t i = 0; i < g; i++) if (rec.phases[i] == 4) rec.phases[i] = 3;
    rec.phases[g - 2] = rec.phases[g - 1] = 4;
    auto seam = [&](float heel) {   // the farthest the left foot or toe moves from the trick's end to the landing's start
        EditorDoc trick, land;
        CHECK(trick.LoadSkeleton(skel, err) && trick.LoadFigure(FigureToJson(rec), kT, err));
        trick.NewClip(kT);
        trick.clip().boardFeet.autoSeat = true;
        trick.clip().boardFeet.lift[0] = heel;
        trick.clip().boardFeet.slide[0][0] = 2.f;
        FigureRec tail;
        CHECK(GroundTailFigure(rec, tail));
        tail.figure = "KickFlip_landing";
        CHECK(land.LoadSkeleton(skel, err));
        land.NewClip(kL);
        CHECK(land.LoadFigure(FigureToJson(tail), kL, err));
        land.LinkStartToTrick(trick);
        CHECK(land.StartLinked());
        std::vector<FTr> a, b;
        trick.ComponentPose(trick.clip().duration, a, false);
        land.ComponentPose(0.f, b, false);
        const PelvisRig rig = BuildPelvisRig(trick.skeleton().names, trick.skeleton().parents.data(), trick.BoneCount());
        float worst = 0.f;
        for (const int i : {rig.foot[0], rig.toe[0]})
            worst = std::max(worst, std::sqrt((a[i].px - b[i].px) * (a[i].px - b[i].px) + (a[i].py - b[i].py) * (a[i].py - b[i].py) + (a[i].pz - b[i].pz) * (a[i].pz - b[i].pz)));
        return worst;
    };
    const float flat = seam(0.f), raised = seam(40.f);
    std::printf("trick -> linked landing, deck just trusted: the left foot moves %.2f cm flat, %.2f cm with a raised heel\n", flat, raised);
    CHECK(flat < 0.3f);
    CHECK(raised < 0.3f);
}
