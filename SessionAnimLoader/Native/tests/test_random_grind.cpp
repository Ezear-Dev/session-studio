// 2026-12-05 (owner: "several BS Smith clips are on and only one plays"): the grind clips that are on for a grind are
// drawn at random like trick clips, once per grind; "_random.json" may add the game's own animation.
#include "check.h"
#include "../src/clip.h"
#include "../src/player.h"
#include "../src/random_draw.h"
#include "../src/trick.h"
#include "../../../SessionStudio/model/library.h"
#include "../../../SessionStudio/model/workspace.h"
#include <windows.h>
#include <map>
#include <memory>
#include <string>

namespace {
Clip Grind(const char* file, const char* grind, int priority = 0, bool on = true) {
    Clip c;
    c.file = file; c.name = file; c.states = ST_Grind; c.trick = grind; c.trickHash = grind[0] ? TrickHash(grind) : 0u;
    c.enabled = on; c.loop = true; c.duration = 1.f; c.priority = priority; c.blendIn = 0.1f; c.blendOut = 0.1f;
    return c;
}
struct Rail {
    std::unique_ptr<Player> p = std::make_unique<Player>();
    ClipSet set;
    uint32_t pop = 1;
    FTr cs[2] = {};
    Rail() {
        const int parent[2] = {-1, 0};
        MirrorMap m;
        m.other = {0, 1}; m.center = {true, true}; m.parent = {-1, 0}; m.conv = {0, 0};
        p->SetRig(parent, 2, m);
        p->SetSeed(12345);
    }
    std::string Frame(const GameState& g) {
        for (int i = 0; i < 2; i++) { cs[i] = FTr{}; cs[i].qw = 1.f; cs[i].sx = cs[i].sy = cs[i].sz = 1.f; }
        p->Apply(cs, 2, &set, g, 1.f / 60.f);
        return p->CurrentClipName();
    }
    GameState On(const char* grind, int stance = STANCE_Normal, bool goofy = false) const {
        GameState g{}; g.popSerial = pop; g.grind = true; g.grindHash = grind[0] ? TrickHash(grind) : 0u;
        g.groundStance = stance; g.goofy = goofy;
        return g;
    }
    std::string Hold(const GameState& g, int frames) {
        std::string r;
        for (int i = 0; i < frames; i++) r = Frame(g);
        return r;
    }
    void Off(int frames) { GameState g{}; g.popSerial = pop; Hold(g, frames); }
    // one grind from start to end: the clip that played ("" = the game's own animation)
    std::string Once(const char* grind, int stance = STANCE_Normal, bool goofy = false) {
        const std::string r = Hold(On(grind, stance, goofy), 30);
        Off(60);
        return r;
    }
};
void Three(Rail& r) {
    r.set.clips.push_back(Grind("s1", "BS_Smith"));
    r.set.clips.push_back(Grind("s2", "BS_Smith"));
    r.set.clips.push_back(Grind("s3", "BS_Smith"));
}
}   // namespace

TEST(grind_clips_that_are_on_take_turns) {
    Rail r;
    Three(r);
    r.set.clips.push_back(Grind("off", "BS_Smith", 0, false));
    std::map<std::string, int> n;
    std::string last = "?";
    int repeats = 0;
    for (int i = 0; i < 90; i++) {
        const std::string c = r.Once("BS_Smith");
        n[c]++;
        if (c == last) repeats++;
        last = c;
    }
    CHECK(n.size() == 3 && n["s1"] > 15 && n["s2"] > 15 && n["s3"] > 15);
    CHECK(repeats == 0);
    CHECK(r.p->LastDraw().serial == 90 && r.p->LastDraw().choices == 3 && r.p->LastDraw().grind);
}

TEST(grind_one_clip_alone_is_not_drawn) {
    Rail r;
    r.set.clips.push_back(Grind("s1", "BS_Smith"));
    r.set.clips.push_back(Grind("any", ""));   // every grind: the named one comes first, as before
    for (int i = 0; i < 10; i++) CHECK(r.Once("BS_Smith") == "s1");
    CHECK(r.Once("BS_Tail") == "any");
    CHECK(r.p->LastDraw().serial == 0);
}

TEST(grind_pick_holds_through_flicker_and_reread) {
    Rail r;
    Three(r);
    bool ok = true;
    for (int i = 0; i < 20; i++) {
        const std::string first = r.Hold(r.On("BS_Smith"), 30);
        r.Off(5);   // under 0.2 s: still the same grind
        ok = ok && r.Hold(r.On("BS_Smith"), 30) == first;
        r.set.generation++;
        ok = ok && r.Hold(r.On("BS_Smith"), 30) == first;
        r.Off(60);
    }
    CHECK(ok);
    CHECK(r.p->LastDraw().serial == 20);
}

TEST(grind_renamed_and_back_keeps_its_pick) {
    Rail r;
    Three(r);
    r.set.clips.push_back(Grind("t1", "BS_Tail"));
    r.set.clips.push_back(Grind("t2", "BS_Tail"));
    bool ok = true;
    for (int i = 0; i < 20; i++) {
        const std::string smith = r.Hold(r.On("BS_Smith"), 30);
        const std::string tail = r.Hold(r.On("BS_Tail"), 30);
        ok = ok && tail[0] == 't' && r.Hold(r.On("BS_Smith"), 30) == smith && r.Hold(r.On("BS_Tail"), 30) == tail;
        r.Off(60);
    }
    CHECK(ok);
}

TEST(grind_pop_then_same_grind_draws_again) {
    Rail r;
    Three(r);
    std::string last = r.Hold(r.On("BS_Smith"), 30);
    bool changed = true;
    for (int i = 0; i < 20; i++) {
        r.pop++;   // an ollie out and back on the rail, under 0.2 s off the grind
        GameState air{}; air.popSerial = r.pop; air.kickflip = true; air.trickHash = TrickHash("Ollie");
        r.Hold(air, 8);
        const std::string now = r.Hold(r.On("BS_Smith"), 30);
        changed = changed && now != last;
        last = now;
    }
    CHECK(changed);
}

TEST(grind_game_animation_takes_its_turn) {
    Rail r;
    r.set.clips.push_back(Grind("s1", "BS_Smith"));
    r.set.clips.push_back(Grind("any", ""));
    DrawSlot s;
    CHECK(DrawSlotOf("Grind-BS_Smith_RGS_regular", s) && s.grind && s.trickHash == TrickHash("BS_Smith"));
    r.set.gameDraw.push_back(s);
    std::map<std::string, int> n;
    for (int i = 0; i < 20; i++) n[r.Once("BS_Smith")]++;
    CHECK(n["s1"] == 10 && n[""] == 10);   // the game's turn: not even the clip for every grind
}

TEST(grind_higher_clip_for_every_grind_plays_alone) {
    Rail r;
    Three(r);
    r.set.clips.push_back(Grind("boss", "", 5));
    for (int i = 0; i < 6; i++) CHECK(r.Once("BS_Smith") == "boss");
    CHECK(r.p->LastDraw().serial == 0);
}

TEST(grind_draw_does_not_touch_a_trick_of_the_same_name) {
    Rail r;
    Three(r);
    DrawSlot trick;
    CHECK(DrawSlotOf("BS_Smith_RGS_regular", trick) && !trick.grind);
    r.set.gameDraw.push_back(trick);   // a trick setting must not add the game to the grind
    for (int i = 0; i < 20; i++) CHECK(!r.Once("BS_Smith").empty());
}

TEST(grind_editor_lists_the_same_draw_as_the_game) {
    const Clip a = Grind("a", "BS_Smith"), b = Grind("b", "BS_Smith"), off = Grind("off", "BS_Smith", 0, false), any = Grind("any", "");
    const std::vector<const Clip*> cs = {&a, &b, &off, &any};
    FigureVariant v; v.state = ST_Grind; v.trick = "BS_Smith";
    const std::vector<std::string> keys = {"Grind-BS_Smith_RGS_regular"};
    const FigureDraw d = DrawFor(cs, v, keys);
    CHECK((d.clips == std::vector<int>{0, 1}) && d.game && d.Choices() == 3);
    CHECK(HasGameDraw(keys, v));
    CHECK(GameDrawToJson(keys).find("Grind-BS_Smith_RGS_regular") != std::string::npos);
    v.trick = "BS_Tail";
    CHECK(DrawFor(cs, v, keys).clips == std::vector<int>{3} && !HasGameDraw(keys, v));
}

TEST(grind_editor_setting_is_apart_from_a_trick_of_the_same_name) {
    wchar_t base[MAX_PATH];
    GetTempPathW(MAX_PATH, base);
    const std::wstring d = std::wstring(base) + L"asn_tests_randomg_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(d.c_str(), nullptr);
    DeleteFileW((d + L"\_random.json").c_str());
    FigureVariant trick; trick.state = ST_Trick; trick.trick = "BS_Smith";
    FigureVariant grind = trick; grind.state = ST_Grind;
    std::vector<std::string> keys;
    std::string err;
    CHECK(SetGameDrawFile(d, trick, true, err) && SetGameDrawFile(d, grind, true, err));
    CHECK(ReadGameDrawFile(d, keys, err) && keys.size() == 2 && HasGameDraw(keys, grind) && HasGameDraw(keys, trick));
    CHECK(SetGameDrawFile(d, grind, false, err));
    CHECK(ReadGameDrawFile(d, keys, err) && keys == std::vector<std::string>{"BS_Smith_RGS_regular"});
    DeleteFileW((d + L"\_random.json").c_str());
    RemoveDirectoryW(d.c_str());
}
