// 2026-12-07 (step 6): "Feet snap the board" for every kind of clip. A missing "snap" reads off for a trick or a landing
// (every older clip plays as before) and on for the others.
#include "check.h"
#include "../src/clip.h"
#include <cstdio>
#include <string>
#include <windows.h>

namespace {
std::string Base(const char* state, const char* extra = "") {
    return std::string(R"({"format":"sanim","version":1,"name":"k","trigger":{"states":[")") + state + R"("]},"play":{"duration":1,"loop":false},"tracks":{"AMXX_Spine2":[{"t":0,"q":[0,0,0,1]}]})" + extra + "}";
}
bool Parse(const std::string& text, Clip& c) { std::string err; return ParseClip(text, "k", c, err); }
}   // namespace

TEST(feet_kinds_default_snap) {
    CHECK(FeetOnBoardKind(ST_Grind) && FeetOnBoardKind(ST_Trick) && FeetOnBoardKind(ST_Landing) && FeetOnBoardKind(ST_Manual) && FeetOnBoardKind(ST_Riding));
    CHECK(!FeetOnBoardKind(ST_OnFoot) && !FeetOnBoardKind(ST_Walking) && !FeetOnBoardKind(ST_Pushing) && !FeetOnBoardKind(ST_Running) && !FeetOnBoardKind(ST_Dismount));
    CHECK(DefaultFeetSnap(ST_Grind) && DefaultFeetSnap(ST_Manual) && DefaultFeetSnap(ST_Riding) && DefaultFeetSnap(ST_Crouch));
    CHECK(!DefaultFeetSnap(ST_Trick) && !DefaultFeetSnap(ST_Landing));
}

TEST(feet_kinds_old_files_read_and_write_as_before) {
    for (const char* st : {"Trick", "Landing"}) {   // no boardFeet at all: snap off, and nothing is written for it
        Clip c;
        CHECK(Parse(Base(st), c));
        CHECK(!c.boardFeet.snap);
        CHECK(ClipToJson(c).find("boardFeet") == std::string::npos);
    }
    for (const char* st : {"Grind", "Manual", "Riding"}) {   // the others: snap on, nothing written
        Clip c;
        CHECK(Parse(Base(st), c));
        CHECK(c.boardFeet.snap);
        CHECK(ClipToJson(c).find("boardFeet") == std::string::npos);
    }
    Clip g;   // an older grind clip with snap off alone keeps its meaning and its bytes
    CHECK(Parse(Base("Grind", R"(,"boardFeet":{"snap":false})"), g));
    CHECK(!g.boardFeet.snap && ClipToJson(g).find(R"("snap": false)") != std::string::npos);
}

TEST(feet_kinds_trick_snap_on_and_values) {
    Clip c;
    CHECK(Parse(Base("Trick", R"(,"boardFeet":{"snap":true,"left":{"turn":10}})"), c));
    CHECK(c.boardFeet.snap && c.boardFeet.turn[0] == 10.f);
    Clip back;
    CHECK(Parse(ClipToJson(c), back) && back.boardFeet.snap && back.boardFeet.turn[0] == 10.f && ClipToJson(back) == ClipToJson(c));
    // values with the snap left off: "snap": false is written (an older mod would read a missing one as on)
    Clip off;
    CHECK(Parse(Base("Landing", R"(,"boardFeet":{"left":{"turn":10}})"), off));
    CHECK(!off.boardFeet.snap);
    const std::string text = ClipToJson(off);
    CHECK(text.find(R"("snap": false)") != std::string::npos);
    Clip again;
    CHECK(Parse(text, again) && !again.boardFeet.snap && again.boardFeet.turn[0] == 10.f);
    // a riding clip with values: snap on by default, nothing about it written
    Clip r;
    CHECK(Parse(Base("Riding", R"(,"boardFeet":{"left":{"turn":10}})"), r));
    CHECK(r.boardFeet.snap && ClipToJson(r).find(R"("snap")") == std::string::npos);
}

// every clip installed in the game reads and writes the same as before this step: no boardFeet appears or disappears
TEST(feet_kinds_installed_clips_unchanged) {
    const std::string dir = "C:/Program Files (x86)/Steam/steamapps/common/Session/SessionGame/Binaries/Win64/Mods/SessionAnimLoader/clips/";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "*.sanim").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int seen = 0;
    do {
        std::string text;
        FILE* f = std::fopen((dir + fd.cFileName).c_str(), "rb");
        if (!f) continue;
        char buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
        std::fclose(f);
        Clip c;
        if (!Parse(text, c)) continue;
        const bool had = text.find("boardFeet") != std::string::npos;
        const bool has = ClipToJson(c).find("boardFeet") != std::string::npos;
        if (had != has) std::printf("boardFeet %s in %s\n", has ? "appears" : "disappears", fd.cFileName);
        CHECK(had == has);
        if (c.states & (ST_Trick | ST_Landing)) CHECK(!c.boardFeet.snap || had);
        seen++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::printf("installed clips checked: %d\n", seen);
}
