// 2026-11-25: named grinds (crooked, smith, feeble...): recording key, clip format, editor variant.
#include "check.h"
#include "../src/trick.h"
#include "../src/clip.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <filesystem>
#include <set>
#include <string>

TEST(grind_named_figure_key_round_trip) {
    FigureVariant v; v.state = ST_Grind; v.trick = "Crooked"; v.stance = STANCE_Switch; v.goofy = true;
    CHECK(FigureKey(v) == "Grind-Crooked_SWS_goofy");
    FigureVariant b;
    CHECK(ParseFigureKey("Grind-Crooked_SWS_goofy", b));
    CHECK(b == v);
    FigureVariant u; u.state = ST_Grind;   // no name: the old key
    CHECK(FigureKey(u) == "Grind_RGS_regular");
    CHECK(ParseFigureKey("Grind_RGS_regular", b));
    CHECK(b.state == ST_Grind && b.trick.empty());
    FigureVariant w; w.state = ST_Grind; w.trick = "Feeble_Grind";   // a name with "_" stays whole
    CHECK(ParseFigureKey(FigureKey(w), b) && b.trick == "Feeble_Grind");
}

TEST(grind_named_clip_format) {
    Clip c;
    c.name = "g"; c.states = ST_Grind; c.trick = "Smith"; c.trickHash = TrickHash("Smith"); c.duration = 1.f;
    Track tr; tr.bone = "AMXX_R_UpperArm"; tr.keys.push_back(Key{0.f, QFromRotatorDeg(10, 0, 0), true});
    c.tracks.push_back(tr);
    Clip back; std::string err;
    CHECK(ParseClip(ClipToJson(c), "g", back, err));
    CHECK(back.trick == "Smith");
    CHECK(back.trickHash == TrickHash("Smith"));
    Clip any = back; any.trick.clear(); any.trickHash = 0;
    CHECK(ClipSpecificity(back) > ClipSpecificity(any));   // a named grind wins over an "every grind" clip
}

TEST(grind_editor_variant_of_a_clip) {
    Clip c; c.states = ST_Grind; c.trick = "Feeble"; c.stances = 1u << STANCE_Normal;
    const FigureVariant v = VariantOfClip(c);
    CHECK(v.state == ST_Grind && v.trick == "Feeble");
    Clip d;
    SetClipVariant(d, v);
    CHECK(d.states == ST_Grind && d.trick == "Feeble" && d.trickHash == TrickHash("Feeble"));
    CHECK(VariantTitle(v).rfind("Grind Feeble", 0) == 0);
}

TEST(grind_catalogue_names_make_cards_and_keys) {
    CHECK(GrindCatalog().size() == 29);
    {   // one card each
        std::set<std::string> seen;
        for (const char* g : GrindCatalog()) CHECK(seen.insert(g).second);
    }
    for (const char* g : GrindCatalog()) {
        FigureVariant v; v.state = ST_Grind; v.trick = g;
        FigureVariant b;
        CHECK(ParseFigureKey(FigureKey(v), b) && b == v);
    }
    CHECK(TrickDisplay("BS_50-50") == "BS 50-50");
    CHECK(TrickDisplay("BS_Over_Willy") == "BS Over Willy");
    CHECK(TrickDisplay("FS_Over_Willy") == "FS Over Willy");
}

TEST(grind_new_clip_is_a_held_pose) {
    EditorDoc doc;
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
    doc.NewClip(v);
    CHECK(doc.clip().hold);
    CHECK(doc.clip().loop);
    FigureVariant m; m.state = ST_Riding;
    doc.NewClip(m);
    CHECK(!doc.clip().hold);   // riding, walking... stay animated loops
}

TEST(grind_board_feet_field) {
    const std::string old = R"({"format":"sanim","version":1,"name":"g","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{"AMXX_Head":[{"t":0,"q":[0,0,0,1]}]}})";
    Clip c; std::string err;
    CHECK(ParseClip(old, "g", c, err));
    CHECK(!HasBoardFeet(c));
    CHECK(ClipToJson(c).find("boardFeet") == std::string::npos);   // an old clip is written as before
    c.boardFeet.knee[1] = -15.f;
    const std::string js = ClipToJson(c);
    CHECK(js.find("boardFeet") != std::string::npos && js.find("left") == std::string::npos);
    Clip back;
    CHECK(ParseClip(js, "g", back, err));
    CHECK(back.boardFeet.knee[0] == 0.f && back.boardFeet.knee[1] == -15.f);
    CHECK(ClipToJson(back) == js);
    // a clip with only knee settings is a clip
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"knee":10}}})", "k", back, err));
    CHECK(back.boardFeet.knee[0] == 10.f);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"knee":200}}})", "k", back, err));
}

TEST(grind_board_feet_slide_turn_field) {
    Clip c; std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"right":{"slide":[2.5,-1],"turn":20}}})", "k", c, err));
    CHECK(c.boardFeet.slide[1][0] == 2.5f && c.boardFeet.slide[1][1] == -1.f && c.boardFeet.turn[1] == 20.f && c.boardFeet.knee[1] == 0.f);
    Clip back;
    CHECK(ParseClip(ClipToJson(c), "k", back, err));
    CHECK(ClipToJson(back) == ClipToJson(c));
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"slide":[50,0]}}})", "k", back, err));
}

TEST(grind_board_feet_lift_field) {
    Clip c; std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"lift":-15}}})", "k", c, err));
    CHECK(c.boardFeet.lift[0] == -15.f && HasBoardFeet(c));
    Clip back;
    CHECK(ParseClip(ClipToJson(c), "k", back, err) && back.boardFeet.lift[0] == -15.f);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"lift":80}}})", "k", back, err));
}

// 2026-12-05 (owner): "Feet snap the board", on by default, written only when off
TEST(grind_board_feet_snap_option) {
    Clip c; std::string err;
    CHECK(ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"left":{"knee":10}}})", "k", c, err));
    CHECK(c.boardFeet.snap);
    CHECK(ClipToJson(c).find("snap") == std::string::npos);
    c.boardFeet.snap = false;
    Clip back;
    CHECK(ParseClip(ClipToJson(c), "k", back, err) && !back.boardFeet.snap && back.boardFeet.knee[0] == 10.f);
    CHECK(!ParseClip(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":["Grind"]},"play":{"duration":1},"tracks":{},"boardFeet":{"snap":3,"left":{"knee":10}}})", "k", back, err));
}

// 2026-12-08 (owner: grinds were missing): every grind the mod recorded in game has a card (skipped without the game)
TEST(every_recorded_grind_has_a_card) {
    namespace fs = std::filesystem;
    const fs::path dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/_figures";
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    const std::set<std::string> cards(GrindCatalog().begin(), GrindCatalog().end());
    int seen = 0;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        FigureVariant v;
        if (!ParseFigureKey(e.path().stem().string(), v) || v.state != ST_Grind || v.trick.empty()) continue;
        seen++;
        if (!cards.count(v.trick)) std::printf("grind recording without a card: %s\n", v.trick.c_str());
        CHECK(cards.count(v.trick) == 1);
    }
    std::printf("grind recordings: %d, all with a card\n", seen);
}
