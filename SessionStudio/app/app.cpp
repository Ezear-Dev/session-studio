// Session Studio -- the application core: files, clips, confirmations, frame, 3D mannequin rig.
// Panels live in app_shell / app_library / app_stage / app_inspector / app_timeline / app_dialogs (.cpp).
#include "app_internal.h"

using namespace app_detail;


App::App(std::wstring exeDir) : exeDir_(std::move(exeDir)) {
    settings_ = exeDir_ + L"SessionStudio.ini";
    {   // UI Phase 1: saved panel sizes and backup folder
        Settings st;
        LoadSettings(settings_, st);
        leftU_ = st.GetFloat("layout.left", leftU_);
        rightU_ = st.GetFloat("layout.right", rightU_);
        bottomU_ = st.GetFloat("layout.bottom", bottomU_);
        bottomDefault_ = st.Get("layout.bottom").empty();   // never dragged: small windows get a smaller timeline
        libTab_ = std::clamp((int)st.GetFloat("library.tab", 0.f), 0, 2);   // UI Phase 2
        clipsAll_ = st.Get("library.all") == "1";
        studio_ = st.Get("ui.studio") == "1";   // UI Phase 3: Creator (default) / Studio
        compactRows_ = st.Get("timeline.compact") == "1";   // UI Phase 4
        loopPreview_ = st.Get("timeline.loop") != "0";      // 2026-11-25: on unless turned off
        allRows_ = st.Get("timeline.allbones") == "1";
        showWelcome_ = st.Get("ui.welcomed") != "1";   // UI Phase 5: first launch
        ws_ = st.Get("ui.workspace") == "browse" ? 0 : 1;   // redesign step 2: Animate unless Browse was left open
        bodyView_ = st.Get("ui.view") != "skeleton";   // 2026-11-26 (mannequin): Body by default
        cardOpen_ = st.Get("ui.card") != "0";         // redesign step 4: the inspector card, shown unless closed
        showFloor_ = st.Get("ui.floor") == "1";       // redesign step 3: the floor, OFF by default (tricks dip below it)
        showRealBoard_ = st.Get("ui.realboard") != "0";   // 2026-11-27: its own setting, on by default
        showCollider_ = st.Get("ui.collider") == "1";     // 2026-12-10: off by default
        showBoard_ = st.Get("ui.board") == "1";        // 2026-11-26 (mannequin stage 2): the board, OFF by default (approximate, see board_mesh.h)
        browseCat_ = st.Get("browse.view");   // redesign step 6
        if (browseCat_ == "Seen in game") browseCat_.clear();   // 2026-11-27: removed collection (Browse and the drawer)
        textSize_ = std::clamp((int)st.GetFloat("ui.textsize", 1.f), 0, 3);   // redesign step 7
        if (ImGui::GetCurrentContext()) ImGui::GetStyle().FontScaleMain = kTextScales[textSize_];   // --selftest has no context
        const std::string bd = st.Get("backupDir");
        backupRoot_ = bd.empty() ? DefaultBackupRoot() : Widen(bd);
    }
    clipsDir_ = FindClipsDir(settings_);
    gameBin_ = GameBinDirFromClips(clipsDir_);
    if (clipsDir_.empty()) dirDialog_ = true;
    std::string err;
    skeletonOk_ = LoadSkeletonFile(err);
    skeletonErr_ = err;
    var_.state = ST_Trick; var_.trick = "KickFlip";
    ScanFolder();
    doc_.NewClip(var_);
    SelectFigure(var_);
    DefaultMode();
    doc_.SeedKeys();
    savedText_ = ClipToJson(doc_.clip());
    BuildLandingPart();   // 2026-11-27: one timeline, two files
}

int App::SelfTest(std::string& report) {
    ScanFolder();
    report = "clips folder: " + (clipsDir_.empty() ? std::string("NOT FOUND") : Narrow(clipsDir_)) + "\n";
    report += "skeleton: " + (skeletonOk_ ? std::to_string(doc_.BoneCount()) + " bones" : "absent (" + skeletonErr_ + ")") + "\n";
    report += "recorded moves: " + std::to_string(figHave_.size()) + "\n";
    for (auto& k : figHave_) report += "  " + k + "\n";
    report += "tricks in the list: " + std::to_string(tricks_.size()) + "\n";
    report += "trick names read in game: " + std::to_string(gTrickNames.Size()) + "\n";
    report += "clips: " + std::to_string(clips_.size()) + ", captures: " + std::to_string(ListClips(true).size()) + "\n";
    // UI Phase 1
    PollGame(99.f);
    report += "game folder (Win64): " + (gameBin_.empty() ? std::string("unknown") : Narrow(gameBin_)) + "\n";
    report += std::string("installed mod: DLL ") + (modNative_ ? "yes" : "no") + ", Lua " + (modLua_ ? "yes" : "no") + "\n";
    report += std::string("game running: ") + (gameRunning_ ? "yes" : "no") + "\n";
    report += "game log: " + (logFound_ ? "v0." + std::to_string(logVersion_) + (logHooked_ ? ", hooked" : ", not hooked") : std::string("absent")) + "\n";
    report += "backups: " + (backupRoot_.empty() ? std::string("unknown") : Narrow(backupRoot_)) + "\n";
    if (skeletonOk_) LoadBodyFile();
    report += "body model: " + (bodyFileRig_.ok ? "body.glb, " + std::to_string(bodyFile_.verts.size()) + " vertices, " + std::to_string(bodyFile_.idx.size() / 3) + " triangles"
                                : !bodyFileErr_.empty() ? "body.glb NOT USED (" + bodyFileErr_ + "), built-in mannequin"
                                : std::string("built-in mannequin (no body.glb next to the editor)")) + "\n";
    report += "board model: " + (boardFile_.ok ? "board.glb, " + std::to_string(boardFile_.verts.size()) + " vertices, " + std::to_string(boardFile_.idx.size() / 3) + " triangles"
                                 : !boardFileErr_.empty() ? "board.glb NOT USED (" + boardFileErr_ + "), drawn board"
                                 : std::string("drawn board (no board.glb next to the editor)")) + "\n";
    return skeletonOk_ ? 0 : 2;
}

// ------------------------------------------------------------------ files
bool App::NeedDir() {
    if (!clipsDir_.empty()) return false;
    dirDialog_ = true;
    Status("choose the game's clips folder first");
    return true;
}

namespace {
const wchar_t* LegacyFigureFile(const FigureVariant& v) {   // v0.7 names, used until the game renames them
    if (v.stance != STANCE_Normal || v.goofy) return nullptr;
    if (v.state == ST_Manual) return L"Manual";
    if (v.state == ST_NoseManual) return L"NoseManual";
    if (v.state == ST_Trick && Lower(v.trick) == "kickflip") return L"Kickflip";
    return nullptr;
}
}

FigureVariant App::FigureSource(const FigureVariant& v) {
    if (v.state != ST_Landing || v.trick.empty()) return v;
    FigureVariant t = v;
    t.state = ST_Trick;
    return t;
}

const Clip* App::TrickClipFor(const FigureVariant& landing) const {
    const FigureVariant tv = FigureSource(landing);
    if (tv.state != ST_Trick) return nullptr;
    if (!doc_.clip().link.empty())   // the open landing's own trick clip, even turned off
        for (auto& ci : clips_) if (ci.err.empty() && ci.clip.link == doc_.clip().link && ClipTargets(ci.clip, tv)) return &ci.clip;
    for (auto& ci : clips_) if (ci.err.empty() && ci.clip.enabled && ClipTargets(ci.clip, tv)) return &ci.clip;
    return nullptr;
}

std::wstring App::FigurePath(const FigureVariant& v0) const {
    const FigureVariant v = FigureSource(v0);
    const std::wstring dir = clipsDir_ + L"\\_figures\\";
    const std::wstring p = dir + Widen(FigureKey(v)) + L".json";
    if (!FileExists(p)) if (const wchar_t* old = LegacyFigureFile(v)) if (FileExists(dir + old + L".json")) return dir + old + L".json";
    return p;
}
bool App::FigureReady(const FigureVariant& v0) const {
    const FigureVariant v = FigureSource(v0);
    if (figHave_.count(Lower(FigureKey(v)))) return true;
    const wchar_t* old = LegacyFigureFile(v);
    return old && figHave_.count(Lower(Narrow(old)));
}
bool App::FigureRedo(const FigureVariant& v) const { return figRedo_.count(Lower(FigureKey(FigureSource(v)))) != 0; }

void App::ScanFolder() {
    figHave_.clear();
    figRedo_.clear();
    if (!clipsDir_.empty()) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((clipsDir_ + L"\\_figures\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                const std::string f = Narrow(fd.cFileName), lf = Lower(f);
                if (lf.size() > 5 && lf.substr(lf.size() - 5) == ".json") figHave_.insert(lf.substr(0, lf.size() - 5));
                else if (lf.size() > 8 && lf.substr(lf.size() - 8) == ".refaire") figRedo_.insert(lf.substr(0, lf.size() - 8));
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    // v0.27: the trick names the mod read in game (a file half written or broken keeps the previous names)
    const std::wstring namesPath = clipsDir_ + L"\\_trick_names.json";
    const uint64_t namesStamp = clipsDir_.empty() ? 0 : FileStamp(namesPath);
    if (namesStamp != namesStamp_) {
        TrickNames fresh;
        std::string text;
        if (namesStamp == 0 || (ReadFileText(namesPath, text) && fresh.Merge(text))) { gTrickNames = std::move(fresh); namesStamp_ = namesStamp; }
    }
    RefreshClips();
    BuildTrickList();
    // the figure shown has been (re)recorded by the game: reload it (the keys stay), in both parts of the timeline
    // (a trick and its landing are read from the same recording)
    if (!clipsDir_.empty() && skeletonOk_ && FileStamp(FigurePath(var_)) != figStamp_) {
        ReloadShownFigure();
        if (doc_.HasFigure()) Status("game animation of \"" + VariantTitleUi(var_) + "\" loaded");
        ReloadOtherPart();
    }
}

void App::ReloadShownFigure() {
    const Clip keep = doc_.clip();
    SelectFigure(var_);
    doc_.clip().states = keep.states; doc_.clip().trick = keep.trick; doc_.clip().trickHash = keep.trickHash;
    if (fileName_.empty() && doc_.clip().tracks.empty() && doc_.SeedKeys() > 0) savedText_ = ClipToJson(doc_.clip());
}

void App::BuildTrickList() {
    std::map<std::string, TrickEntry> byLower;
    std::vector<std::string> order;
    auto add = [&](const std::string& base, int stance, const char* cat) {
        const std::string k = Lower(base);
        auto it = byLower.find(k);
        if (it == byLower.end()) { byLower[k] = TrickEntry{base, cat, 0}; order.push_back(k); it = byLower.find(k); }
        it->second.stances |= (uint8_t)(1u << stance);
    };
    for (auto& t : TrickCatalog()) {
        std::string b; int s;
        if (SplitTrickName(t.full, b, s)) add(b, s, t.category);
    }
    tricks_.clear();
    for (auto& k : order) tricks_.push_back(byLower[k]);
}

bool App::LoadSkeletonFile(std::string& err) {
    if (clipsDir_.empty()) { err = "clips folder unknown"; return false; }
    std::string text;
    if (!ReadFileText(clipsDir_ + L"\\_skeleton.json", text)) { err = "_skeleton.json not found: start the game once with the mod installed"; return false; }
    mrigBuilt_ = false;   // 2026-11-26 (mannequin): calibrate the body again on the new skeleton
    return doc_.LoadSkeleton(text, err);
}

void App::SelectFigure(const FigureVariant& v) {
    std::string text, err;
    const std::wstring path = FigurePath(v);
    figStamp_ = clipsDir_.empty() ? 0 : FileStamp(path);
    // 2026-11-25 landing sync: the landing of one trick shows the trick's recording after the ground contact
    if (clipsDir_.empty() || !ReadFileText(path, text)) text.clear();
    if (v.state == ST_Landing && !v.trick.empty() && !text.empty()) {
        FigureRec tr, tail;   // 2026-11-27: the board's nose is chosen on the whole trick, before the cut
        if (!ParseFigure(text, tr, err)) text.clear();
        else if (doc_.FaceBoardForward(tr), !GroundTailFigure(tr, tail)) { text.clear(); err = "landing not recorded: record the trick again (“record again” button)"; }
        else { tail.figure = FigureKey(v); text = FigureToJson(tail); }
    }
    if (!clipsDir_.empty() && !text.empty() && doc_.LoadFigure(text, v, err)) figErr_.clear();
    else {
        doc_.ClearFigure(v);
        figErr_ = FigureReady(v) ? (err.empty() ? std::string("unreadable file") : err) : std::string();
        if (!figErr_.empty()) Status("recording " + VariantTitleUi(v) + ": " + figErr_);
    }
    // 2026-11-25: riding clips can go on with the game's dismount (same stance and feet)
    doc_.ClearDismountFigure();
    if (v.state == ST_Riding && !clipsDir_.empty()) {
        FigureVariant dv = v; dv.state = ST_Dismount; dv.trick.clear();
        std::string dt, de;
        if (ReadFileText(FigurePath(dv), dt)) doc_.LoadDismountFigure(dt, de);
    }
    var_ = v;
    originT_ = 0.f;
}

void App::RequestRerecord(const FigureVariant& v0) {
    if (NeedDir()) return;
    const FigureVariant v = FigureSource(v0);
    const std::wstring dir = clipsDir_ + L"\\_figures";
    CreateDirectoryW(clipsDir_.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    if (WriteFileAtomic(dir + L"\\" + Widen(FigureKey(v)) + L".refaire", "refaire\n")) {
        figRedo_.insert(Lower(FigureKey(v)));
        Status("« " + VariantTitleUi(v) + "\" will be recorded again the next time you do it in game");
    } else Status("could not write the re-record request");
}

std::vector<std::string> App::ListClips(bool captures) const {
    std::vector<std::string> v;
    if (clipsDir_.empty()) return v;
    const std::wstring dir = captures ? clipsDir_ + L"\\captures" : clipsDir_;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.sanim").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        v.push_back((captures ? "captures\\" : "") + Narrow(fd.cFileName));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(v.begin(), v.end());
    return v;
}

void App::RefreshClips() {
    clips_.clear();
    captures_ = ListClips(true);   // UI Phase 2: Captures tab (not listed every frame)
    for (auto& f : ListClips(false)) {
        std::string text, err;
        ClipInfo ci;
        ci.file = f;
        // UI Phase 2: a broken file stays in the list (with its error) instead of silently disappearing;
        // its empty Clip (states 0) targets nothing, so it plays no part in conflicts or counts
        if (!ReadFileText(clipsDir_ + L"\\" + Widen(f), text)) ci.err = "cannot read";
        else if (!ParseClip(text, f, ci.clip, err)) { ci.clip = Clip{}; ci.clip.states = 0; ci.err = err; }
        clips_.push_back(std::move(ci));
    }
    if (!ReadGameDrawFile(clipsDir_, gameDraw_, gameDrawErr_)) gameDraw_.clear();
    else gameDrawErr_.clear();
    // clips that would play on the variant shown, in the player's order
    conflicts_.clear();
    conflictsDraw_ = false;
    struct E { std::string file; const Clip* c; bool me; };
    std::vector<E> es;
    const Clip& me = doc_.clip();
    if (me.enabled && ClipTargets(me, var_)) es.push_back({fileName_.empty() ? std::string("(this clip, not saved yet)") : fileName_, &me, true});
    for (auto& ci : clips_) {
        if (ci.file == fileName_ || !ci.clip.enabled || !ClipTargets(ci.clip, var_)) continue;
        // the landings of other trick clips never compete with this one: each plays after its own
        if (var_.state == ST_Landing && !var_.trick.empty() && ci.clip.trickHash && ci.clip.link != me.link) continue;
        es.push_back({ci.file, &ci.clip, false});
    }
    // what takes turns here, with the open clip as it is now (saved or not)
    std::vector<const Clip*> now{&me};
    for (auto& ci : clips_) if (ci.err.empty() && ci.file != fileName_) now.push_back(&ci.clip);
    const FigureDraw draw = DrawFor(now, var_, gameDraw_);
    if (es.size() + (draw.game ? 1 : 0) < 2) return;
    conflictsDraw_ = draw.Choices() >= 2;
    std::stable_sort(es.begin(), es.end(), [](const E& a, const E& b) {
        if (a.c->priority != b.c->priority) return a.c->priority > b.c->priority;
        return ClipSpecificity(*a.c) > ClipSpecificity(*b.c);
    });
    for (size_t i = 0; i < es.size(); i++) {
        bool in = false;
        for (int k : draw.clips) in = in || now[k] == es[i].c;
        conflicts_.push_back(es[i].file + (!in ? "" : conflictsDraw_ ? "  <- in the draw" : "  <- plays") + (es[i].me ? "  [this clip]" : ""));
    }
    if (draw.game) conflicts_.push_back("Game animation  <- in the draw");
}

bool App::ClipTargets(const Clip& c, const FigureVariant& v) const {
    return ClipPlaysOn(c, v);   // redesign step 6: the rule lives in model/library (tested)
}

void App::OpenFile(const std::string& name) {
    std::string text, err;
    if (!ReadFileText(clipsDir_ + L"\\" + Widen(name), text)) { Status("cannot read " + name); return; }
    if (!doc_.OpenClip(text, name, err)) { Status(name + ": " + err); return; }
    const Clip keep = doc_.clip();
    // show the variant the user was on if the clip covers it, else the clip's own variant
    const FigureVariant v = ClipTargets(keep, var_) ? var_ : doc_.Variant();
    SelectFigure(v);
    doc_.clip().states = keep.states; doc_.clip().trick = keep.trick; doc_.clip().trickHash = keep.trickHash;   // an opened clip keeps its trigger
    const bool capture = name.rfind("captures\\", 0) == 0;
    fileName_ = capture ? "" : name;
    savedText_ = capture ? "" : ClipToJson(doc_.clip());
    sel_ = -1;
    t_ = 0.f;
    playing_ = false;
    scanAge_ = 99.f;
    Status("opened: " + name + (doc_.HasLockedTracks() ? " (has locked bones: kept as they are)" : "") +
           (doc_.HasOldLandingPart() ? " (old built-in landing: pose the landing after the violet line)" : ""));
    BuildLandingPart();   // 2026-11-27: a trick shows its landing on the same timeline
}

std::string App::AutoName() const {
    const std::string base = FigureKey(var_);
    for (int i = 1; i < 1000; i++) {
        const std::string n = base + (i == 1 ? std::string() : "_" + std::to_string(i)) + ".sanim";
        if (!FileExists(clipsDir_ + L"\\" + Widen(n))) return n;
    }
    return base + "_x.sanim";
}

bool App::SaveAs(const std::string& raw, bool overwriteOk) {
    if (NeedDir()) return false;
    std::string name = raw, nerr;
    if (!NormalizeClipName(name, nerr)) { Status(nerr); return false; }   // UI Phase 2: shared with Rename
    if (!overwriteOk && name != fileName_ && FileExists(clipsDir_ + L"\\" + Widen(name))) {
        overwriteName_ = name;
        popOverwrite_ = true;
        return false;
    }
    if (doc_.HasPending()) CommitKeyNow(true);
    // a trick clip saved as a second file ("Save as") is a new trick clip: a link of its own, and a landing of its own
    bool forked = false;
    if (doc_.IsTrickClip() && !doc_.clip().link.empty()) {
        for (auto& ci : clips_)
            if (ci.err.empty() && ci.file != name && (ci.clip.states & ST_Trick) && ci.clip.link == doc_.clip().link) forked = true;
        if (forked) {
            doc_.clip().link = NewLinkId();
            if (hasComp_ && !inLanding_) { comp_.doc.clip().link = doc_.clip().link; comp_.fileName.clear(); comp_.savedText.clear(); }
        }
    }
    std::string err;
    const std::string text = doc_.SaveText(err);
    if (text.empty()) { Status("not saved: " + err); return false; }
    const std::wstring path = clipsDir_ + L"\\" + Widen(name);
    // UI Phase 1: keep the previous version outside the game folder before replacing it
    LastSave ls;
    std::string old;
    ls.unchanged = ReadFileText(path, old) && old == text;
    if (!ls.unchanged && !BackupClip(path, backupRoot_, BackupStamp(), 20, &ls.backup, ls.backupErr) && ls.backupErr.empty()) ls.backupErr = "?";
    const std::wstring log = gameBin_.empty() ? std::wstring() : gameBin_ + L"\\SessionAnimLoader.native.log";
    ls.logFrom = log.empty() ? 0 : FileSizeOf(log);
    ls.gameWasRunning = IsGameRunning();
    if (!WriteFileAtomic(path, text)) { Status("cannot write to the clips folder (try again)"); return false; }
    ls.any = true;
    ls.file = name;
    { const std::time_t now = std::time(nullptr); std::tm tm{}; localtime_s(&tm, &now); char b[16]; std::strftime(b, sizeof(b), "%H:%M:%S", &tm); ls.clock = b; }
    lastSave_ = ls;
    fileName_ = name;
    doc_.clip().file = name;
    savedText_ = ClipToJson(doc_.clip());
    RefreshClips();   // at once: which landing goes with which trick clip is read from this list
    scanAge_ = 99.f;
    gameAge_ = 99.f;
    if (!ls.backupErr.empty()) Status("saved: " + name + " -- WARNING, the previous version could not be backed up (" + ls.backupErr + ")");
    else if (ClipHasNoEffect(doc_.clip())) Status("saved: " + name + " -- WARNING, this clip changes nothing in game (no rotation, no offset): move a body part first");
    else Status("saved: " + name + " -- do \"" + VariantTitleUi(var_) + "\" in game to see it");
    if (forked && hasComp_ && !inLanding_ && !landLocked_) {   // the copy's own landing is written with it
        SwapParts();
        SaveAs(LandingName(comp_.fileName), true);
        SwapParts();
    }
    return true;
}

void App::SaveCurrent() {
    if (NeedDir()) return;
    // 2026-11-27 (one timeline, two files): the trick, then its landing if it needs it (named after the trick, and never
    // written without it)
    if (doc_.HasPending()) CommitKeyNow(true);
    LinkLandingSeam();   // the files written hold the same pose on both sides of the seam
    LinkLandingFiles();
    const bool fromLanding = hasComp_ && inLanding_;
    if (fromLanding) SwapParts();
    auto saveOpen = [&]() {
        const std::string name = !fileName_.empty() ? fileName_ : hasComp_ && inLanding_ ? LandingName(comp_.fileName) : AutoName();
        if (doc_.clip().name.empty() || doc_.clip().name == "nouveau_clip") doc_.clip().name = name.substr(0, name.size() - 6);
        return SaveAs(name, true);
    };
    bool ok = saveOpen();
    if (ok && hasComp_ && (PartNeedsSave(true, comp_.doc, comp_.fileName, comp_.savedText) || (fromLanding && !comp_.fileName.empty()))) {
        SwapParts();
        ok = saveOpen();
        SwapParts();
    }
    if (fromLanding && hasComp_) SwapParts();   // back under the playhead
    if (ok && afterSave_) { afterSave_ = false; Proceed(); }
}

// P6: a new clip adds to the game's animation (Ajouter); without the recorded animation it can only replace
void App::DefaultMode() {
    if (!doc_.clip().tracks.empty()) return;
    doc_.SetMode(doc_.HasFigure() ? Mode::Additive : Mode::Replace);
}

bool App::Dirty() const {
    if (!hasComp_) return ClipToJson(doc_.clip()) != savedText_;
    return PartNeedsSave(inLanding_, doc_, fileName_, savedText_) || PartNeedsSave(!inLanding_, comp_.doc, comp_.fileName, comp_.savedText);
}

void App::Status(const std::string& s) {
    status_ = s;
    statusAge_ = 0.f;
    // redesign step 2: kept for the game pill popup (the status strip is gone)
    char clock[16] = "";
    const std::time_t now = std::time(nullptr);
    std::tm lt{};
    if (localtime_s(&lt, &now) == 0) std::strftime(clock, sizeof(clock), "%H:%M:%S", &lt);
    msgs_.push_back(Msg{clock, s});
    if (msgs_.size() > 12) msgs_.erase(msgs_.begin());
}

bool App::CommitKeyNow(bool quiet) {
    if (!doc_.HasPending()) { if (!quiet) Status("nothing to key: rotate a bone first"); return false; }
    if (LandingLockedHere()) { Status("the landing is locked (the game's): unlock it in Clip settings to pose it"); return false; }
    if (doc_.StartLinked() && doc_.KeyTime(t_) < 1e-3f) { Status("the landing starts where the trick ends: pose the end of the trick, or a later moment of the landing"); return false; }
    if (doc_.LockedAt(doc_.KeyTime(t_))) {   // 2026-11-26 (task 3): the locked start / end stays the game's pose
        Status("start and end are locked to the game's pose: pose between them, or discard the change");
        return false;
    }
    if (doc_.clip().mode == Mode::Additive && !doc_.HasFigure()) {
        Status("additive needs the game animation: do \"" + VariantTitleUi(var_) + "\" once in game");
        return false;
    }
    // 2026-11-25 FIX (user: Ctrl+Z / Undo did nothing): the automatic key no longer adds its own undo step. That
    // step held the change not yet keyed: undoing it gave the change back, and the auto key set the same key again at
    // once. The gesture already made its step (before the change): one undo = the whole gesture, key included.
    if (!quiet) doc_.Checkpoint("key");
    // 2026-11-25: natural shoulder: an arm raised above 60 deg lifts its clavicle too (hand kept in place)
    if (shoulderAuto_) for (int side = 0; side < 2; side++) {
        bool armPending = false;
        for (int b = 0; b < doc_.BoneCount() && !armPending; b++) if (doc_.ArmSide(b) == side && doc_.Pending(b, nullptr)) armPending = true;
        if (armPending && doc_.Shoulder(side, t_).elevation > EditorDoc::kShoulderStart) doc_.FixShoulder(side, t_, true, false);
    }
    doc_.CommitKey(t_);
    return true;
}

// P6: auto key: once a gesture is over (rings, IK arrows, sliders), the change becomes a key at the current time
void App::AutoKey() {
    if (!autoKey_ || !doc_.HasPending()) { autoKeyFailed_ = false; return; }
    if (autoKeyFailed_ || ImGuizmo::IsUsing() || ImGui::IsAnyItemActive() || dragKey_) return;
    if (!CommitKeyNow(true)) autoKeyFailed_ = true;
}

// ------------------------------------------------------------------ confirmations
void App::Request(Ask a) {
    ask_ = a;
    if (doc_.HasPending()) { popPending_ = true; return; }
    if ((a == Ask::New || a == Ask::Open || a == Ask::Close || a == Ask::ChangeFigure) && Dirty()) { popUnsaved_ = true; return; }
    Proceed();
}

void App::Proceed() {
    const Ask a = ask_;
    ask_ = Ask::None;
    const bool thenNew = a == Ask::ChangeFigure && newAfterPick_;   // redesign step 6: "New clip for this variant"
    newAfterPick_ = false;
    switch (a) {
        case Ask::ChangeTime:
            if (askGlobal_ >= 0.f) { SetShared(askGlobal_); askGlobal_ = -1.f; }   // 2026-11-27: may move to the other part
            else t_ = askTime_;
            playing_ = false;
            break;
        case Ask::Play:   // at the end: from the start (of the trick, on one timeline)
            if (hasComp_) { if (SharedT() >= Parts().Total() - 1e-4f) SetShared(0.f); }
            else if (doc_.HeldTrickPose() || t_ >= doc_.clip().duration - 1e-4f) t_ = 0.f;   // held: the whole move
            playing_ = true;
            break;
        case Ask::ChangeFigure: {
            LeaveLanding();   // 2026-11-27: from the trick part
            // another variant: open its first clip, or start a new clip for it
            var_ = askVar_;
            // 2026-11-27 (user): open the clip that plays on it (else the first one made for it), not just the first in the list
            std::vector<const Clip*> ptrs;
            for (auto& ci : clips_) ptrs.push_back(ci.err.empty() ? &ci.clip : nullptr);
            const int pick = ClipToOpen(ptrs, askVar_);
            if (pick >= 0) { const std::string f = clips_[pick].file; OpenFile(f); break; }
            doc_.NewClip(askVar_);
            SelectFigure(askVar_);
            DefaultMode();
            doc_.SeedKeys();
            if (const Clip* tc = TrickClipFor(askVar_)) doc_.SeedLandingFromTrick(*tc);   // a new trick landing starts where the trick ends
            fileName_.clear();
            savedText_ = ClipToJson(doc_.clip());
            sel_ = -1; t_ = 0.f; playing_ = false;
            scanAge_ = 99.f;
            BuildLandingPart();
            break;
        }
        case Ask::Open: LeaveLanding(); OpenFile(askFile_); break;
        case Ask::New:
            LeaveLanding();
            doc_.NewClip(var_);
            SelectFigure(var_);
            DefaultMode();
            doc_.SeedKeys();
            fileName_.clear();
            savedText_ = ClipToJson(doc_.clip());
            sel_ = -1; t_ = 0.f; playing_ = false;
            scanAge_ = 99.f;
            BuildLandingPart();
            break;
        case Ask::CopyTo: {
            LeaveLanding();
            doc_.Checkpoint("copy to");
            doc_.RetargetVariant(askVar_);
            const Clip keep = doc_.clip();
            SelectFigure(askVar_);
            doc_.clip() = keep;
            fileName_.clear();
            savedText_.clear();
            doc_.clip().name = "nouveau_clip";
            scanAge_ = 99.f;
            Status("clip copied to \"" + VariantTitleUi(askVar_) + "\" (not saved yet: Ctrl+S)");
            BuildLandingPart();
            break;
        }
        case Ask::Close: quit_ = true; break;
        case Ask::Save: SaveCurrent(); break;
        case Ask::SaveAs: saveDialog_ = true; strncpy_s(nameBuf_, (fileName_.empty() ? AutoName() : fileName_).c_str(), _TRUNCATE); break;
        default: break;
    }
    if (thenNew) { ask_ = Ask::New; Proceed(); }
}

void App::AfterUndoRedo() {
    doc_.IkEnd();
    // the restored trigger may target another figure: show its original animation
    const Clip keep = doc_.clip();
    if (!ClipTargets(keep, var_)) { SelectFigure(VariantOfClip(keep)); doc_.clip() = keep; }
    if (sel_ >= doc_.BoneCount()) sel_ = -1;
}

// ------------------------------------------------------------------ frame
void App::Frame(float dt) {
    ImGuizmo::BeginFrame();
    statusAge_ += dt;
    scanAge_ += dt;
    if (scanAge_ > 2.f) { scanAge_ = 0.f; ScanFolder(); }

    const Clip& c = doc_.clip();
    doc_.lockKnee = lockKnee_;
    if (doc_.HasPending()) playing_ = false;   // time never moves under a pending change
    if (playing_ && hasComp_) {   // 2026-11-27: the trick, then its landing; the loop goes back to the trick's start
        int part = inLanding_ ? 1 : 0;
        float local = t_;
        const bool run = AdvanceTime(Parts(), part, local, dt * playSpeed_, loopPreview_);
        if ((part == 1) != inLanding_) SwapParts();
        t_ = local;
        if (!run) playing_ = false;
    } else if (playing_ && doc_.CanPlay()) {
        t_ += dt * playSpeed_;
        // 2026-11-25: "Loop" replays a one-shot clip in the editor only (the clip file is unchanged)
        if (t_ > c.duration) { if ((doc_.LoopsInTime() || loopPreview_) && c.duration > 0.f) t_ = std::fmod(t_, c.duration); else { t_ = c.duration; playing_ = false; } }
    }
    if (originPlaying_ && doc_.FigureDuration() > 0.f) originT_ = std::fmod(originT_ + dt * playSpeed_, doc_.FigureDuration());
    // a held grind / ground trick is edited at the middle of the move; only Play shows the other instants
    if (doc_.HeldTrickPose()) { if (!playing_) t_ = doc_.HeldViewTime(); }
    else if (doc_.EffectiveDrive() == Drive::ManualRatio) t_ = ClipTime(c, 0.f, doc_.SimulatedRatio());

    if (wantClose_) { wantClose_ = false; Request(Ask::Close); }
    PollGame(dt);
    LinkLandingSeam();   // 2026-11-27: before anything is drawn or saved
    {   // 2026-11-26 (task 3): a trick's end is free when the trick has a landing clip for all its variants
        std::string missing;
        doc_.SetHasLandingCover(doc_.IsTrickClip() && HasLandingForAllVariants(doc_.clip(), missing));
    }

    // redesign step 2: two workspaces (Browse: the Library; Animate: stage, inspector, timeline, Library drawer)
    HeaderBar();
    if (ws_ == 0) BrowseView();   // redesign step 6: the real Browse page (the old Library stays as the Animate drawer)
    else {
        ViewPanel();
        TimelinePanel();
        if (drawer_) TricksPanel();   // drawn after the stage: on top of it
    }
    Splitters();
    Toast();
    WelcomeWindow();   // UI Phase 5
    Dialogs();
    Shortcuts();
    AutoKey();
}

// ------------------------------------------------------------------ 3D mannequin (2026-11-26, PLAN-MANNEQUIN stage 1)
App::~App() = default;

void App::SetGraphics(ID3D11Device* dev, ID3D11DeviceContext* ctx) {
    stage_ = std::make_unique<StageRenderer>();
    stageErr_.clear();
    if (!stage_->Init(dev, ctx, stageErr_)) { stage_.reset(); if (stageErr_.empty()) stageErr_ = "unknown error"; }
}

void App::ReleaseGraphics() { stage_.reset(); }

// which way the torso and the face look: calibrated once on a standing figure (the face looks the way of the chest
// there), else a riding one, else the current pose
void App::BuildBodyRig(const std::vector<FTr>& current) {
    mrigBuilt_ = true;
    std::vector<FTr> cal;
    std::string skel, fig, err;
    if (!clipsDir_.empty() && ReadFileText(clipsDir_ + L"\\_skeleton.json", skel)) {
        for (const char* key : {"OnFoot_RGS_regular", "Riding_RGS_regular"}) {
            FigureVariant v;
            if (!ParseFigureKey(key, v) || !ReadFileText(clipsDir_ + L"\\_figures\\" + Widen(key) + L".json", fig)) continue;
            EditorDoc tmp;
            if (!tmp.LoadSkeleton(skel, err) || !tmp.LoadFigure(fig, v, err)) continue;
            tmp.OriginPose(0.f, cal);
            break;
        }
    }
    if (cal.size() != (size_t)doc_.BoneCount()) cal = current;
    mrig_ = BuildMannequinRig(doc_.skeleton(), cal);
    brig_ = BuildBoardRig(doc_.skeleton());
    LoadBodyFile();
    if (!bodyFileErr_.empty()) Status("body.glb not used (" + bodyFileErr_ + "): built-in mannequin shown");
}

void App::LoadBodyFile() {
    if (!bodyFileRead_) {
        bodyFileRead_ = true;
        const std::wstring path = exeDir_ + L"body.glb";
        std::string bytes;
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) bodyFileErr_.clear();
        else if (!ReadFileText(path, bytes)) bodyFileErr_ = "the file cannot be opened";
        else if (!LoadBodyModel(bytes, bodyFile_, bodyFileErr_)) bodyFile_ = BodyModel{};
        else bodyFileErr_.clear();
    }
    if (!boardFileRead_) {
        boardFileRead_ = true;
        const std::wstring path = exeDir_ + L"board.glb";
        std::string bytes;
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) boardFileErr_.clear();
        else if (!ReadFileText(path, bytes)) boardFileErr_ = "the file cannot be opened";
        else if (!LoadBoardModel(bytes, boardFile_, boardFileErr_)) boardFile_ = BoardModel{};
        else boardFileErr_.clear();
        if (!boardFileErr_.empty()) Status("board.glb not used (" + boardFileErr_ + "): drawn board shown");
    }
    bodyFileRig_ = BodyRig{};
    if (!bodyFile_.idx.empty()) {   // matched again each time: the skeleton may have changed
        std::string err;
        bodyFileErr_ = BindBodyModel(bodyFile_, doc_.skeleton(), bodyFileRig_, err) ? std::string() : err;
    }
}
