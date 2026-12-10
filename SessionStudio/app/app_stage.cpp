// Session Studio -- 3D stage: limbs, stage toolbar, camera, tool info, the view and its gizmos.
#include "app_internal.h"
#include "../model/ik.h"   // ShortestArc (the turn ring of a grind foot)

using namespace app_detail;


int App::LimbBone(int k) const {
    if (k < 0 || k >= kLimbs) return -1;
    const SkeletonFile& s = doc_.skeleton();
    for (int b = 0; b < (int)s.names.size(); b++) if (s.names[b] == kLimbBoneName[k]) return b;
    return -1;
}

// v0.32: a grind's knee (the calf bone stands for it)
int App::KneeBone(int side) const {
    const SkeletonFile& s = doc_.skeleton();
    for (int b = 0; b < (int)s.names.size(); b++) if (s.names[b] == (side == 0 ? "AMXX_L_Calf" : "AMXX_R_Calf")) return b;
    return -1;
}
void App::SelectKnee(int side) {
    const int b = KneeBone(side);
    if (b < 0 || !doc_.BoardFeetOn()) return;
    sel_ = b;
    ikMode_ = true;
    Status(doc_.BoardLeg(b) ? "knee: drag the arrows, the knee turns; the foot stays on the board" : "free leg: drag the knee");
}

void App::SelectLimb(int k) {
    const int b = LimbBone(k);
    if (b < 0) return;
    if (k == 4) {
        if (doc_.PelvisBone() < 0) { Status("pelvis not found in the skeleton"); return; }
        sel_ = b;
        pelvisTurn_ = false;   // 2026-12-06: picking the pelvis gives its arrows, as before; Rotate gives the rings
        Status("pelvis: drag the arrows to raise, lower or shift the body; the feet stay in place");
        return;
    }
    if ((k == 2 || k == 3) && doc_.BoardLeg(b)) {   // v0.32: a grind's foot stays on the board
        sel_ = b;
        ikMode_ = true;
        Status("foot on the board: Pull slides it (vertical arrow: up lifts the heel, down lifts the toes); Rotate turns it flat");
        return;
    }
    if (!doc_.IsEditable(b)) {
        Status(k == 2 || k == 3 ? "feet can only be edited in a trick clip (otherwise the feet stay on the board)" : "locked bone");
        return;
    }
    sel_ = b;
    int ra, rb, rc, rd;
    ikMode_ = k <= 3 || doc_.IkHandle(b, ra, rb, rc, rd) == IkJoint::Spine;   // hands and feet, the head and the chest: drag them (IK)
    Status(k <= 1 ? (bodyFollow_ ? "hand: drag it; far from the body, the chest and shoulder follow" : "hand: drag it")
         : k <= 3 ? "foot: drag it, the knee follows" : ikMode_ ? "pull: bend the back, neck or head" : "rings: rotate the bone");
}

// redesign step 3 (2026-11-27): the stage tools float over the edges of the 3D view. They are child windows: the view
// does not get the mouse under them, so a ring or an arrow can never be grabbed through a tool (ImGuizmo only reacts
// when the stage window itself is hovered). The middle of the view stays free for the rings.
namespace {
// gizmo sizes (ImGuizmo clip space, its default is 0.1): 2026-12-07, owner: the rings were too big
constexpr float kArrowSize = 0.1f, kRingSize = 0.065f;
std::map<std::string, ImVec2> g_overlaySize;   // size of each card at the last frame (to place it by its corner)

// a floating card; pivot (0..1) says which point of the card sits on the anchor
bool BeginOverlay(const char* id, const ImVec2& anchor, const ImVec2& pivot) {
    const ImVec2 sz = g_overlaySize[id];
    ImGui::SetCursorScreenPos(ImVec2(std::round(anchor.x - sz.x * pivot.x), std::round(anchor.y - sz.y * pivot.y)));
    const float fs = ImGui::GetFontSize();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::Alpha(theme::Surface, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, theme::Line);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, std::round(fs * 0.75f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(fs * 0.3f), std::round(fs * 0.3f)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(fs * 0.25f), std::round(fs * 0.25f)));
    return ImGui::BeginChild(id, ImVec2(0, 0),
                             ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY,
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}
void EndOverlay(const char* id) {
    g_overlaySize[id] = ImGui::GetWindowSize();
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}
// a thin vertical separator between groups of buttons
void VSep() {
    ImGui::SameLine();
    const float h = ImGui::GetFrameHeight();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + 2.f, p.y + h * 0.2f), ImVec2(p.x + 2.f, p.y + h * 0.8f), theme::U32(theme::Line), 1.f);
    ImGui::Dummy(ImVec2(5.f, h));
    ImGui::SameLine();
}
} // namespace

ImVec2 App::OverlaySize(const char* id) const { auto it = g_overlaySize.find(id); return it == g_overlaySize.end() ? ImVec2(0, 0) : it->second; }

void App::StageOverlays(const ImVec2& p0, const ImVec2& sz) {
    const float fs = ImGui::GetFontSize();
    const float m = std::round(fs * 0.6f);
    const int n = doc_.BoneCount();

    // ---- tools, top centre: what a drag does, and the ring space
    if (BeginOverlay("##tools", ImVec2(p0.x + sz.x * 0.5f, p0.y + m), ImVec2(0.5f, 0.f))) {
        const bool pelvisSel = sel_ >= 0 && sel_ == doc_.PelvisBone();
        int a, b2, c2, d2;
        const int bSide = sel_ >= 0 && sel_ < n ? doc_.LegSide(sel_) : -1;
        const bool boardLeg = bSide >= 0 && doc_.BoardLeg(sel_);   // v0.32: knee and foot of a grind
        const bool boardKnee = boardLeg && IsKneeBone(doc_.skeleton().names[sel_]);
        const bool ikHere = sel_ >= 0 && sel_ < n && !pelvisSel && (boardLeg || doc_.IkHandle(sel_, a, b2, c2, d2) != IkJoint::None);
        if (ui::Toggle("Rotate##tool", pelvisSel ? pelvisTurn_ : !(ikMode_ && ikHere) && !boardKnee, boardKnee)) { ikMode_ = false; if (pelvisSel) pelvisTurn_ = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotate (I toggles)\nRings around the bone: drag a ring to rotate the bone (and its children).\nOn the pelvis: turns it, the feet stay.");
        ImGui::SameLine();
        if (ui::Toggle("Pull (IK)##tool", pelvisSel ? !pelvisTurn_ : ikMode_ && ikHere, !pelvisSel && sel_ >= 0 && !ikHere)) {
            ikMode_ = true;
            pelvisTurn_ = false;   // the pelvis: arrows again
            if (sel_ >= 0 && !ikHere && !pelvisSel) Status("pull (IK): works on a hand, elbow, shoulder, foot, knee, the back, the neck or the head");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pull (I toggles)\nArrows on the hand, elbow, shoulder, foot or knee: the rest of the arm or leg follows.\nOn the chest or the back: bend or straighten the back. On the neck or head: tilt them.\nOn the pelvis: arrows that move it, the feet stay (as Move).");
        ImGui::SameLine();
        if (ui::Toggle("Move##tool", pelvisSel && !pelvisTurn_, !pelvisSel)) { pelvisTurn_ = false; if (!pelvisSel) SelectLimb(4); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Move the pelvis (key 5): raises, lowers or shifts the whole body; the feet stay in place.");
        VSep();
        const bool rotating = sel_ >= 0 && !pelvisSel && !(ikMode_ && ikHere) && !boardLeg;
        if (ui::Toggle("Local##space", !worldMode_, !rotating)) worldMode_ = false;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Local rings: they follow the bone's orientation.");
        ImGui::SameLine();
        if (ui::Toggle("World##space", worldMode_, !rotating)) worldMode_ = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("World rings: they stay aligned with the ground and the vertical.");
    }
    EndOverlay("##tools");

    // ---- view options, top right
    if (BeginOverlay("##view", ImVec2(p0.x + sz.x - m, p0.y + m), ImVec2(1.f, 0.f))) {
        const std::string vl = theme::HasIcons() ? theme::Glyph(theme::Icon::View) + "  View" : std::string("View");
        if (ui::Button((vl + "##viewmenu").c_str(), ui::Kind::Ghost)) ImGui::OpenPopup("##viewmenu");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Body or skeleton, ghost of the game's animation, board, volumes.");
        if (ImGui::BeginPopup("##viewmenu")) {
            ImGui::TextDisabled("Show");
            if (ImGui::RadioButton("Body", bodyView_) && !bodyView_) { bodyView_ = true; stageErrShown_ = false; SaveSetting(settings_, "ui.view", "body"); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", bodyFileRig_.ok
                ? "The body model body.glb: what is in front, which way a limb is twisted (yellow stripe = the bone's front face).\nIt is not your character: its clothes and shape may differ. The game stays the real test."
                : "A solid body: what is in front, which way a limb is twisted (yellow stripe = the bone's front face).\nIt is not your character: no clothes, no real skin. The game stays the real test.");
            ImGui::SameLine();
            if (ImGui::RadioButton("Skeleton", !bodyView_) && bodyView_) { bodyView_ = false; SaveSetting(settings_, "ui.view", "skeleton"); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("The bone lines, as before.");
            ImGui::Separator();
            if (bodyView_) {   // user 2026-11-27: the ghost is useful on the body, not in the skeleton view
                ui::Switch("##ghost", &ghost_, "Ghost");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Blue: the game's original animation, to compare.");
            }
            if (ui::Switch("##floor", &showFloor_, "Floor")) SaveSetting(settings_, "ui.floor", showFloor_ ? "1" : "0");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("A floor at the game's ground reference (height 0), with the skater's front in red.\nIn tricks, the game's own animation dips below it for a few frames (the pop):\nthe feet then go through it. That is the recording, not your clip.");
            if (ui::Switch("##realboard", &showRealBoard_, "Board")) SaveSetting(settings_, "ui.realboard", showRealBoard_ ? "1" : "0");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("The game's board as it moved when this movement was recorded (light arrow = nose).\nIn game, physics moves it a little differently every time. Trucks and wheels are drawn rigid.\nYour clip does not change the board.");
            if (doc_.HasRealBoard()) {
                if (ui::Switch("##collider", &showCollider_, "Collider")) SaveSetting(settings_, "ui.collider", showCollider_ ? "1" : "0");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("The shape the feet bump into when you move them (Studio only):\nthe deck, the trucks and wheels, and the selected leg's test points\n(dots: the shoe; circles: the shin). Red: inside the board.");
            }
            if (doc_.HasFigure() && !doc_.HasRealBoard()) {
                ImGui::TextDisabled("This recording has no board:\nuse \"record again\", then do the move in game.");
                if (ui::Switch("##board", &showBoard_, "Approximate board")) SaveSetting(settings_, "ui.board", showBoard_ ? "1" : "0");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("An APPROXIMATE board from the animation's board bones, for recordings without the real one.\nIt does not flip in tricks, and the feet may not sit exactly on it. Use it as a rough guide only.");
            }
            if (!bodyView_) {
                ui::Switch("##volumes", &showVolumes_, "Volumes");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Limb volumes: the yellow line shows the bone's front face.\nA bone twisted on itself shows this way.");
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        // redesign step 4 (user 2026-11-27: "Clip settings" next to "Inspector"; "Options" was tried, then the user went back to "Inspector")
        if (ui::Toggle("Inspector##card", !clipPanel_ && cardOpen_)) {
            if (clipPanel_) { clipPanel_ = false; cardOpen_ = true; }
            else cardOpen_ = !cardOpen_;
            SaveSetting(settings_, "ui.card", cardOpen_ ? "1" : "0");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(!clipPanel_ && cardOpen_ ? "Hide the Inspector card: the 3D view takes the whole width." : "Show the Inspector card: what is selected and its options.");
        ImGui::SameLine();
        if (ui::Toggle("Clip settings##clipset", clipPanel_)) clipPanel_ = !clipPanel_;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The settings of the clip, in the card on the right: name, mode (add / replace), on in game,\nwho sees it, length, lock start and end, landing of this trick, copy to another variant.\nStudio mode: the advanced settings too.");
        ImGui::SameLine();
        ui::IconButton("stagehelp", theme::Icon::Help, "?", false, ui::Kind::Ghost);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("In the view:\n  click: pick a body part or a bone; click in the void: deselect\n  right-click + drag: orbit the view\n  middle-click + drag: pan the view\n  wheel: zoom\n\nKeyboard:\n  1-7: body parts   I: rotate / pull (IK)   F: center\n  Space: play   left / right arrows: previous / next frame   Home / End: start / end of the clip\n  K: set key   Del: delete the selected keys   Esc: deselect the keys\n  Ctrl+S: save   Ctrl+Z / Ctrl+Y: undo / redo   Ctrl+N: new clip   Ctrl+O: open\n  Tab: Browse / Animate   B: Library drawer\n\nTimeline:\n  Ctrl + wheel (or wheel on the ruler): zoom   Shift + wheel or middle-click: scroll\n\nF1: every shortcut");
    }
    EndOverlay("##view");

    // ---- camera, bottom right
    if (BeginOverlay("##camera", ImVec2(p0.x + sz.x - m, p0.y + sz.y - m), ImVec2(1.f, 1.f))) {
        if (theme::HasIcons()) { ImGui::AlignTextToFramePadding(); ImGui::TextColored(theme::Text3, "%s", theme::Glyph(theme::Icon::Camera).c_str()); ImGui::SameLine(); }
        if (sel_ < 0) ImGui::BeginDisabled();
        if (ui::Button("Center##cam", ui::Kind::Ghost)) CenterOnSelection();
        if (sel_ < 0) ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip(sel_ < 0 ? "Center (F): pick a body part first." : "Center (F): the view turns around the chosen part.");
        ImGui::SameLine();
        if (ui::Button("Reset##cam", ui::Kind::Ghost)) CameraPreset(0);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back to the starting view (the whole skater).");
        ImGui::SameLine();
        if (ui::Button("1/4 turn##cam", ui::Kind::Ghost)) CameraPreset(1);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Turns the view a quarter turn around the skater.");
        ImGui::SameLine();
        if (ui::Button("Top##cam", ui::Kind::Ghost)) CameraPreset(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("View from above.");
    }
    EndOverlay("##camera");
}

void App::CenterOnSelection() {
    if (sel_ < 0 || sel_ >= doc_.BoneCount()) return;
    std::vector<FTr> cs;
    doc_.ComponentPose(t_, cs, false);
    const FTr d = Disp(cs[sel_]);
    cam_.target[0] = d.px; cam_.target[1] = d.py; cam_.target[2] = d.pz;
    cam_.dist = std::min(cam_.dist, 140.f);   // redesign step 3 fix: and comes closer (never further)
}

void App::CameraPreset(int k) {
    const OrbitCamera def;
    if (k == 0) {   // redesign step 3 fix (user: Reset did not go back to the right place): frame the skater as posed now
        cam_ = def;
        std::vector<FTr> cs;
        doc_.ComponentPose(t_, cs, false);
        const SkeletonFile& s = doc_.skeleton();
        float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
        int count = 0;
        for (int b = 0; b < (int)cs.size() && b < (int)s.names.size(); b++) {
            const std::string& nm = s.names[b];
            if (nm.rfind("SKXX_", 0) == 0 || nm.find("IK_") != std::string::npos || nm == "AMXX_Master" || nm == "AMXX_Root") continue;
            const FTr d = Disp(cs[b]);
            const float p[3] = {d.px, d.py, d.pz};
            for (int i = 0; i < 3; i++) { mn[i] = std::min(mn[i], p[i]); mx[i] = std::max(mx[i], p[i]); }
            count++;
        }
        if (count) {
            for (int i = 0; i < 3; i++) { mn[i] -= 12.f; mx[i] += 12.f; }   // the body around the joints
            FrameBox(cam_, mn, mx, stageAspect_);
        }
    }
    else if (k == 1) { cam_.yawDeg = std::fmod(cam_.yawDeg + 90.f, 360.f); if (cam_.pitchDeg > 70.f) cam_.pitchDeg = def.pitchDeg; }
    else { cam_.pitchDeg = 85.f; }
}

void App::ToolInfo(std::string& what, std::string& tool, ImVec4& col) const {
    const int n = doc_.BoneCount();
    if (sel_ < 0 || sel_ >= n) { what = "Nothing selected"; tool = "click a body part"; col = kMuted; return; }
    what.clear();
    for (int k = 0; k < kLimbs; k++) if (LimbBone(k) == sel_) what = kLimbLabel[k];
    if (what.empty()) what = BoneLabelUi(doc_.skeleton().names[sel_]);
    if (sel_ == doc_.PelvisBone()) { tool = pelvisTurn_ ? "Turn (the feet stay)" : "Move (the feet stay)"; col = theme::AccentHi; return; }
    if (doc_.BoardLeg(sel_)) {   // v0.32: a leg of a clip on the board: the board handles
        const bool knee = IsKneeBone(doc_.skeleton().names[sel_]);
        tool = knee ? "Pull the knee (foot on the board)" : ikMode_ ? "Pull: slide the foot, vertical arrow = heel / toes" : "Turn the foot flat";
        col = ImVec4(0.212f, 0.773f, 0.941f, 1.f);
        return;
    }
    int a, b, c, d;
    const IkJoint j = ikMode_ ? doc_.IkHandle(sel_, a, b, c, d) : IkJoint::None;
    if (j == IkJoint::Spine) {
        const bool back = doc_.skeleton().names[sel_].find("Spine") != std::string::npos;
        tool = back ? "Pull the back (bend / straighten)" : "Pull the head (neck and head)";
        col = ImVec4(0.212f, 0.773f, 0.941f, 1.f);
        return;
    }
    if (j != IkJoint::None) {
        const bool leg = IsLegBone(doc_.skeleton().names[sel_]);
        tool = j == IkJoint::Mid ? (leg ? "Pull the knee (IK)" : "Pull the elbow (IK)") : j == IkJoint::Root ? "Pull the shoulder (IK)" : (leg ? "Pull the foot (IK)" : "Pull the hand (IK)");
        col = ImVec4(0.212f, 0.773f, 0.941f, 1.f);   // hands / feet: the limb cyan
        return;
    }
    tool = worldMode_ ? "Rotate (world rings)" : "Rotate (local rings)";
    col = theme::Warn;
}

void App::PelvisProps() {
    ImGui::SeparatorText("Pelvis");
    float v[3];
    doc_.PelvisOffset(t_, v);
    const EditorDoc::State before = doc_.SaveState();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::DragFloat3("##pel", v, 0.2f, -60.f, 60.f, "%.1f cm")) doc_.SetPendingPelvis(v);
    if (ImGui::IsItemActivated()) doc_.CheckpointState(before, "pelvis (keyboard)");
    ImGui::TextDisabled("offset X / Y / Z (cm, Z = up)");
    if (ImGui::Button("Reset to zero")) { doc_.Checkpoint("pelvis to zero"); const float z[3] = {0, 0, 0}; doc_.SetPendingPelvis(z); }
    float rot[3];
    doc_.PelvisRot(t_, rot);
    const EditorDoc::State beforeRot = doc_.SaveState();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::DragFloat3("##pelrot", rot, 0.3f, -kPelvisRotMax, kPelvisRotMax, "%.1f°")) doc_.SetPelvisRot(rot, t_);
    if (ImGui::IsItemActivated()) doc_.CheckpointState(beforeRot, "pelvis turn (keyboard)");
    ImGui::TextDisabled("turn about X / Y / Z (needs mod v0.32 or later)");
    if (!doc_.clip().pelvisRot.empty() && ImGui::Button("No pelvis turn")) { doc_.Checkpoint("pelvis turn off"); doc_.clip().pelvisRot.clear(); }
    ImGui::TextWrapped("The upper body follows the pelvis. The feet stay in place: the legs bend or stretch.");
}

void App::ViewPanel() {
    const Layout L = Lay();
    Place(L.stage.x, L.stage.y, L.stage.w, L.stage.h);
    // redesign step 3 (2026-11-27): the view fills its panel (no title, no padding); the tools float over its edges
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    BeginPanel("3D view", kPanel | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const ImVec2 pp0 = ImGui::GetCursorScreenPos();   // the whole panel
    ImVec2 psz = ImGui::GetContentRegionAvail();
    if (psz.x < 50) psz.x = 50;
    if (psz.y < 50) psz.y = 50;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fsz = ImGui::GetFontSize();
    const float round = ImGui::GetStyle().WindowRounding;
    // redesign step 4: the 3D view (camera, picking, rings) uses the panel minus the inspector card on the right, so the
    // skater is centred in the free part and no ring ever sits under the card
    const float cardM = std::round(fsz * 0.6f);
    const float cardW = std::min(L.right, psz.x * 0.45f);
    const bool cardShown = skeletonOk_ && (cardOpen_ || clipPanel_);
    const ImVec2 p0 = pp0;
    ImVec2 sz(std::max(50.f, psz.x - (cardShown ? cardW + cardM : 0.f)), psz.y);
    {   // background: a vertical gradient (lighter at the top), rounded like the panel
        const ImU32 top = theme::U32(ImVec4(0.078f, 0.090f, 0.114f, 1.f)), bot = theme::U32(ImVec4(0.039f, 0.043f, 0.059f, 1.f));   // darker (user 2026-11-27)
        const ImVec2 p1(pp0.x + psz.x, pp0.y + psz.y);
        dl->AddRectFilled(pp0, ImVec2(p1.x, pp0.y + 2.f * round), top, round, ImDrawFlags_RoundCornersTop);
        dl->AddRectFilled(ImVec2(pp0.x, p1.y - 2.f * round), p1, bot, round, ImDrawFlags_RoundCornersBottom);
        dl->AddRectFilledMultiColor(ImVec2(pp0.x, pp0.y + round), ImVec2(p1.x, p1.y - round), top, top, bot, bot);
    }

    if (!skeletonOk_) {   // empty state: a card in the middle of the view
        const float cw = std::min(sz.x - fsz * 2.f, fsz * 30.f);
        ImGui::SetCursorScreenPos(ImVec2(p0.x + (sz.x - cw) * 0.5f, p0.y + sz.y * 0.3f));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw);
        if (theme::Strong()) ImGui::PushFont(theme::Strong(), 0.f);
        ImGui::TextUnformatted("The game has not written the skater's skeleton yet");
        if (theme::Strong()) ImGui::PopFont();
        ImGui::TextColored(theme::Text2, "Start the game once with the mod installed and put the skater on the board: it writes _skeleton.json into the clips folder.");
        if (!skeletonErr_.empty()) ImGui::TextColored(theme::Text3, "%s", skeletonErr_.c_str());
        ImGui::PopTextWrapPos();
        if (ui::Button("Retry", ui::Kind::Primary)) { std::string err; skeletonOk_ = LoadSkeletonFile(err); skeletonErr_ = err; if (skeletonOk_) { ScanFolder(); SelectFigure(var_); } }
        ImGui::SameLine();
        if (ui::Button("Choose the clips folder")) dirDialog_ = true;
        ImGui::EndGroup();
        ImGui::End();
        return;
    }
    // messages about the view, drawn as banners at the bottom left (never ImGui items: nothing may catch the mouse there)
    struct Banner { std::string text; ImVec4 col; };
    std::vector<Banner> banners;

    // No ImGui item under the rings (otherwise ImGuizmo can never activate): camera and picking read the mouse directly.
    ImGuiIO& io = ImGui::GetIO();
    const bool inRect = io.MousePos.x >= p0.x && io.MousePos.y >= p0.y && io.MousePos.x < p0.x + sz.x && io.MousePos.y < p0.y + sz.y;
    const bool hovered = inRect && ImGui::IsWindowHovered();
    const float aspect = sz.x / sz.y;
    stageAspect_ = aspect;
    if (!camFramed_) { camFramed_ = true; CameraPreset(0); }   // the first view frames the skater
    if (hovered && camDrag_ < 0) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) camDrag_ = ImGuiMouseButton_Right;
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) camDrag_ = ImGuiMouseButton_Middle;
    }
    if (camDrag_ >= 0) {
        if (!ImGui::IsMouseDown(camDrag_)) camDrag_ = -1;
        else if (camDrag_ == ImGuiMouseButton_Right) {
            cam_.yawDeg -= io.MouseDelta.x * 0.4f;
            cam_.pitchDeg = std::clamp(cam_.pitchDeg + io.MouseDelta.y * 0.4f, -89.f, 89.f);
        } else {
            const float yr = cam_.yawDeg * 3.14159265f / 180.f;
            const float k = cam_.dist * 0.0025f;
            const float rx = -std::sin(yr), ry = std::cos(yr);
            cam_.target[0] -= rx * io.MouseDelta.x * k;
            cam_.target[1] -= ry * io.MouseDelta.x * k;
            cam_.target[2] += io.MouseDelta.y * k;
        }
    }
    if (hovered && io.MouseWheel != 0.f) cam_.dist = std::clamp(cam_.dist * std::pow(0.88f, io.MouseWheel), 30.f, 3000.f);

    const int n = doc_.BoneCount();
    const SkeletonFile& s = doc_.skeleton();
    std::vector<FTr> cs, gh;
    doc_.ComponentPose(t_, cs, false);
    const bool landLockedHere = LandingLockedHere();   // 2026-11-27: the game's landing is shown, nothing is posed
    if (landLockedHere) doc_.LockedLandingPose(t_, comp_.doc, cs);   // 2026-12-10: the trick fades out over it, as in game
    if (originFocus_) doc_.OriginPose(originT_, gh); else doc_.ComponentPose(t_, gh, true);
    std::vector<FTr> dcs(n), dgh(n);
    for (int b = 0; b < n; b++) { dcs[b] = Disp(cs[b]); dgh[b] = Disp(gh[b]); }
    // gestures (rings, IK arrows) start from the pose WITHOUT the leg weight: what they set is a key value
    std::vector<FTr> csG = cs, dcsG = dcs;
    if (doc_.IsTrickClip()) { doc_.ComponentPose(t_, csG, false, true); for (int b = 0; b < n; b++) dcsG[b] = Disp(csG[b]); }
    // pose shown: the same whether a leg is selected or not, as in game. 2026-11-26 fix (user: a foot moved at 0.53 s
    // went back when another bone was picked): the selected leg used to be drawn without the leg weight. Legs are
    // posed only before the catch (LegFrozenAt), where both poses are the same.
    std::vector<FTr> csV = cs, dcsV = dcs;
    const bool legFrozen = sel_ >= 0 && sel_ < n && doc_.LegFrozenAt(sel_, t_);
    // 2026-11-26: start / end locked to the game's pose: nothing is posed there (task 3)
    const bool lockedHere = sel_ >= 0 && sel_ < n && doc_.LockedAt(doc_.KeyTime(t_));
    const bool poseBlocked = legFrozen || lockedHere || landLockedHere;

    auto PU = [&](const float u[3], ImVec2& out) {   // UE component point -> screen
        const float p[3] = {u[0], -u[1], u[2]};
        float sx, sy;
        if (!Project(cam_, aspect, p, sz.x, sz.y, sx, sy)) return false;
        out = ImVec2(p0.x + sx, p0.y + sy);
        return true;
    };
    auto P = [&](const FTr& t, ImVec2& out) {   // display transform -> screen
        const float p[3] = {t.px, t.py, t.pz};
        float sx, sy;
        if (!Project(cam_, aspect, p, sz.x, sz.y, sx, sy)) return false;
        out = ImVec2(p0.x + sx, p0.y + sy);
        return true;
    };
    dl->PushClipRect(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), true);
    // redesign step 3, second fix (user 2026-11-27, "maybe remove the floor?"): in the game's recordings the ground
    // reference is height 0 (root bones and board at 0, feet about 11 cm up on the board), but tricks dip far below it for a
    // few frames (KickFlip pop: -40 cm). A floor there reads as "feet through the floor", a lower one as "floating".
    // The floor is now an option (View > Floor, off by default), always at the game's height 0.
    if (showFloor_) {
        for (int i = -10; i <= 10; i++) {   // ground: 5 m, the lines fade away from the skater
            const float a[3] = {i * 25.f, -250.f, 0.f}, b[3] = {i * 25.f, 250.f, 0.f}, c[3] = {-250.f, i * 25.f, 0.f}, d[3] = {250.f, i * 25.f, 0.f};
            ImVec2 pa, pb;
            const float k = 1.f - std::fabs((float)i) / 11.f;
            const ImU32 gc = theme::U32(ImVec4(0.30f, 0.33f, 0.40f, 1.f), i == 0 ? 0.0f : 0.55f * k * k);   // centre lines: drawn below, coloured
            if (PU(a, pa) && PU(b, pb)) dl->AddLine(pa, pb, gc);
            if (PU(c, pa) && PU(d, pb)) dl->AddLine(pa, pb, gc);
        }
        {   // orientation (user: "1/4 turn" looked like the skater turned): coloured centre lines and the word "front" on the
            // floor, so a turn of the camera reads as one. +X = where the skater faces (front), red; Y, green
            ImVec2 pa, pb;
            const float xa[3] = {-250.f, 0.f, 0.f}, xb[3] = {250.f, 0.f, 0.f}, ya[3] = {0.f, -250.f, 0.f}, yb[3] = {0.f, 250.f, 0.f};
            if (PU(ya, pa) && PU(yb, pb)) dl->AddLine(pa, pb, IM_COL32(95, 211, 138, 120), 1.5f);
            if (PU(xa, pa) && PU(xb, pb)) dl->AddLine(pa, pb, IM_COL32(229, 83, 75, 150), 1.5f);
            const float fr[3] = {120.f, 0.f, 0.f};
            if (PU(fr, pa)) dl->AddText(ImVec2(pa.x + 4.f, pa.y - fsz - 2.f), IM_COL32(229, 83, 75, 200), "front");
        }
        {   // a soft contact shadow on the ground under the skater (stacked discs, darker in the middle)
            float cx = 0.f, cy = 0.f;
            int nb = 0;
            for (const char* fb : {"AMXX_L_Foot", "AMXX_R_Foot", "AMXX_Pelvis"})
                for (int b = 0; b < n; b++) if (s.names[b] == fb) { cx += csV[b].px; cy += csV[b].py; nb++; }
            if (nb) {
                cx /= (float)nb; cy /= (float)nb;
                for (int ring = 0; ring < 4; ring++) {
                    const float rad = 22.f + ring * 9.f;
                    ImVec2 pts[32];
                    bool ok = true;
                    for (int i = 0; i < 32 && ok; i++) {
                        const float ang = i * 6.2831853f / 32.f;
                        const float g[3] = {cx + std::cos(ang) * rad, cy + std::sin(ang) * rad * 0.8f, 0.f};
                        ok = PU(g, pts[i]);
                    }
                    if (ok) dl->AddConvexPolyFilled(pts, 32, IM_COL32(0, 0, 0, 34));
                }
            }
        }
    }
    {   // orientation axes in the top-left corner (always): a turn of the camera reads as one (user: "1/4 turn" looked
        // like the skater turned). Directions of the skater's front (+X, red), side (Y, green) and up (Z, blue)
        const ImVec2 c(p0.x + fsz * 2.6f, p0.y + fsz * 2.6f);
        const float L = fsz * 1.7f;
        const float o[3] = {cam_.target[0], -cam_.target[1], cam_.target[2]};   // UE point at the view's centre
        ImVec2 so;
        if (PU(o, so)) {
            struct Ax { float d[3]; ImU32 col; const char* label; };
            const Ax axes[3] = {{{1, 0, 0}, IM_COL32(229, 83, 75, 230), "front"}, {{0, 1, 0}, IM_COL32(95, 211, 138, 210), ""}, {{0, 0, 1}, IM_COL32(91, 140, 255, 210), "up"}};
            dl->AddCircleFilled(c, L * 1.25f, theme::U32(theme::Bg0, 0.55f));
            ImVec2 dir[3];
            float len[3], maxLen = 1e-3f;
            for (int k = 0; k < 3; k++) {   // projected directions; an axis pointing at the camera looks shorter
                const float q[3] = {o[0] + axes[k].d[0] * 20.f, o[1] + axes[k].d[1] * 20.f, o[2] + axes[k].d[2] * 20.f};
                ImVec2 sq;
                len[k] = 0.f;
                if (!PU(q, sq)) continue;
                dir[k] = ImVec2(sq.x - so.x, sq.y - so.y);
                len[k] = std::sqrt(dir[k].x * dir[k].x + dir[k].y * dir[k].y);
                maxLen = std::max(maxLen, len[k]);
            }
            for (int k = 0; k < 3; k++) {
                if (len[k] < 1e-3f) continue;
                const float s2 = L / maxLen;
                const ImVec2 e(c.x + dir[k].x * s2, c.y + dir[k].y * s2);
                dl->AddLine(c, e, axes[k].col, 2.f);
                dl->AddCircleFilled(e, 2.5f, axes[k].col);
                if (*axes[k].label) dl->AddText(ImVec2(e.x + (dir[k].x >= 0.f ? 3.f : -ImGui::CalcTextSize(axes[k].label).x - 3.f), e.y - fsz * 0.5f), axes[k].col, axes[k].label);
            }
        }
    }
    auto boneIdx = [&](const char* name) { for (int b = 0; b < n; b++) if (s.names[b] == name) return b; return -1; };

    // board (P6, line drawing): replaced on 2026-11-26 by the solid board of the stage picture (board_mesh.h)

    auto skip = [&](int b) { return s.names[b].rfind("SKXX_", 0) == 0 || s.names[b].find("IK_UPNODE") != std::string::npos; };
    // 2026-11-25 (user): the reference bones on the floor (Master, Root) and their link to the pelvis looked like a stick
    // holding the skater by the hips; they are not body parts, so they are not drawn
    auto refBone = [&](int b) { return b >= 0 && (s.names[b] == "AMXX_Master" || s.names[b] == "AMXX_Root"); };
    // 2026-11-26 (mannequin): the solid body, drawn with depth into a picture, under the ghost, dots, handles and rings
    bool body = false;
    if ((bodyView_ || showBoard_ || showRealBoard_) && stage_ && stage_->Ready()) {
        if (!mrigBuilt_) BuildBodyRig(csV);
        std::vector<const Mesh*> meshes;
        bool bodyBuilt = false;
        // 2026-11-27: the game's recorded board, at the same instant as the pose shown (also in the skeleton view); a
        // recording without it can show the approximate board from the skeleton's board bones
        if (doc_.HasFigure() && brig_.ok) {
            if (doc_.HasRealBoard()) {
                BoardPose bp;
                if (showRealBoard_ && (landLockedHere ? doc_.OriginBoard(t_, bp) : doc_.BoardAt(t_, bp)) &&
                    (boardFile_.ok ? PlaceBoardModel(boardFile_, bp, brig_.deck, board_) : BuildRealBoardMesh(bp, brig_.deck, board_)))
                    meshes.push_back(&board_);
            } else if (showBoard_) {
                float tmp[3];
                const bool recorded = doc_.OriginPos(brig_.deck, t_, tmp);   // old figures: rotations only (set on its wheels)
                // the skeleton's deck bone stands for the model's Flipper bone (5.3 / 5.23 cm over the ground at rest)
                const bool drawn = boardFile_.ok && brig_.deck < (int)csV.size()
                                       ? PlaceBoardModel(boardFile_, csV[(size_t)brig_.deck], !recorded, brig_.deck, board_)
                                       : BuildBoardMesh(brig_, csV, recorded, board_);
                if (drawn) meshes.push_back(&board_);
            }
        }
        if (bodyView_ && (bodyFileRig_.ok || mrig_.ok)) {
            auto rgba = [](int r, int g, int b) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u; };
            std::vector<uint32_t> cols(n);
            std::vector<uint32_t> tints(n, 0u);   // body.glb keeps the colours of its parts: the same cues, laid over them
            auto over = [&](int a, int r, int g, int b) { return (rgba(r, g, b) & 0x00FFFFFFu) | ((uint32_t)a << 24); };
            for (int b = 0; b < n; b++) {
                // 2026-11-26 second look: one clay colour (the timeline already shows what is animated)
                uint32_t c = rgba(200, 196, 189);                                   // body: warm clay (redesign step 3)
                if (!doc_.IsEditable(b) && b != doc_.PelvisBone()) { c = rgba(128, 131, 140); tints[b] = over(90, 20, 22, 30); }   // locked part: darker
                if (b == sel_) { c = rgba(255, 107, 26); tints[b] = over(255, 255, 107, 26); }   // selected part (theme::Accent)
                cols[b] = c;
            }
            // the stripe on the selected part only
            if (bodyFileRig_.ok) SkinBodyModel(bodyFile_, bodyFileRig_, csV, tints, body_, sel_ >= 0 ? sel_ : -1);
            else BuildMannequinMesh(mrig_, csV, cols, body_, sel_ >= 0 ? sel_ : -1);
            meshes.push_back(&body_);
            bodyBuilt = true;
        }
        if (!meshes.empty()) {
            float vp[16], eye[3];
            StageViewProj(cam_, aspect, vp);
            cam_.Eye(eye);   // display space: back to UE (Y mirrored)
            float dir[3] = {cam_.target[0] - eye[0], -(cam_.target[1] - eye[1]), cam_.target[2] - eye[2]};
            const float dl2 = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            if (dl2 > 1e-6f) for (float& x : dir) x /= dl2;
            if (ID3D11ShaderResourceView* srv = stage_->Render((int)std::lround(sz.x), (int)std::lround(sz.y), vp, dir, meshes)) {
                dl->AddImageRounded((ImTextureID)(intptr_t)srv, p0, ImVec2(p0.x + sz.x, p0.y + sz.y), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, round, cardShown ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersAll);
                body = bodyBuilt;
            }
        }
    }
    if (bodyView_ && !body && !stageErrShown_) {   // the body cannot be drawn: the skeleton view, and why
        stageErrShown_ = true;
        Status("Body view unavailable (" + (stage_ ? std::string("the body could not be built from this skeleton") : stageErr_.empty() ? std::string("no graphics device") : stageErr_) + "): skeleton shown");
    }
    if (ghost_ && bodyView_) for (int b = 0; b < n; b++) {
        const int p = s.parents[b];
        if (p < 0 || skip(b) || refBone(b) || refBone(p)) continue;
        ImVec2 a, c;
        if (P(dgh[p], a) && P(dgh[b], c)) dl->AddLine(a, c, kColGhost, 3.f);
    }
    // limb volumes (P6): a box per bone along its axes, the bone's +Y face in bright: a twist of the bone is visible
    if (showVolumes_ && !body) {
        std::vector<int> mainChild(n, -1);
        std::vector<float> len(n, 0.f);
        for (int b = 0; b < n; b++) {
            const int p = s.parents[b];
            if (p < 0 || skip(b) || refBone(b) || refBone(p)) continue;
            const float d = std::sqrt((csV[b].px - csV[p].px) * (csV[b].px - csV[p].px) + (csV[b].py - csV[p].py) * (csV[b].py - csV[p].py) + (csV[b].pz - csV[p].pz) * (csV[b].pz - csV[p].pz));
            if (d > len[p]) { len[p] = d; mainChild[p] = b; }
        }
        for (int b = 0; b < n; b++) {
            if (skip(b) || refBone(b)) continue;
            const float hw = LimbHalf(s.names[b]);
            if (hw <= 0.f) continue;
            const FTr& T = csV[b];
            float L2 = len[b];
            float dir[3] = {1.f, 0.f, 0.f};   // bone length axis, in bone space
            if (mainChild[b] >= 0 && L2 > 3.f) {
                const FTr& C = csV[mainChild[b]];
                float v[3] = {C.px - T.px, C.py - T.py, C.pz - T.pz};
                const Quat inv = QInv(TrQ(T));
                QRotVec(inv, v[0], v[1], v[2]);
                dir[0] = v[0] / L2; dir[1] = v[1] / L2; dir[2] = v[2] / L2;
            } else if (s.names[b].find("Head") != std::string::npos) L2 = 22.f;
            else continue;
            // two axes across the bone (bone space), the first one as close to local Y as possible
            float u[3] = {0, 1, 0};
            const float du = u[0] * dir[0] + u[1] * dir[1] + u[2] * dir[2];
            for (int k = 0; k < 3; k++) u[k] -= du * dir[k];
            float nu = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            if (nu < 0.2f) { u[0] = 0; u[1] = 0; u[2] = 1; const float d2 = dir[2]; for (int k = 0; k < 3; k++) u[k] -= d2 * dir[k]; nu = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); }
            for (float& x : u) x /= nu;
            const float w[3] = {dir[1] * u[2] - dir[2] * u[1], dir[2] * u[0] - dir[0] * u[2], dir[0] * u[1] - dir[1] * u[0]};
            const float ha = hw, hb = hw * (s.names[b].find("Spine") != std::string::npos || s.names[b].find("Pelvis") != std::string::npos ? 0.6f : 0.85f);
            ImVec2 sp[2][4];
            bool ok = true;
            const float cu[4] = {1, -1, -1, 1}, cw[4] = {1, 1, -1, -1};
            for (int e = 0; e < 2 && ok; e++) for (int k = 0; k < 4 && ok; k++) {
                const float t0 = e ? L2 : 0.f, taper = e ? 0.8f : 1.f;
                float lp[3];
                for (int d = 0; d < 3; d++) lp[d] = dir[d] * t0 + (u[d] * cu[k] * ha + w[d] * cw[k] * hb) * taper;
                float wp[3]; Xf(T, lp[0], lp[1], lp[2], wp);
                ok = PU(wp, sp[e][k]);
            }
            if (!ok) continue;
            const bool selB = b == sel_;
            const ImU32 col = selB ? IM_COL32(255, 107, 26, 160) : doc_.TrackOf(b) ? IM_COL32(120, 220, 140, 110) : IM_COL32(200, 200, 210, 70);
            for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) dl->AddLine(sp[e][k], sp[e][(k + 1) % 4], col, 1.f);
            for (int k = 0; k < 4; k++) dl->AddLine(sp[0][k], sp[1][k], k == 0 ? IM_COL32(255, 230, 120, 200) : col, k == 0 ? 2.f : 1.f);
        }
    }
    // 2026-12-10 (owner: "show the collider"): the solid the foot handles bump into, and the selected leg's test points
    if (showCollider_ && doc_.HasRealBoard()) {
        BoardPose cbp;
        if (landLockedHere ? doc_.OriginBoard(t_, cbp) : doc_.BoardAt(t_, cbp)) {
            std::vector<float> seg;
            BoardSolidLines(cbp, seg);
            const ImU32 colSolid = theme::U32(theme::ColliderSolid);
            for (size_t i = 0; i + 5 < seg.size(); i += 6) {
                ImVec2 a, c;
                if (PU(&seg[i], a) && PU(&seg[i + 3], c)) dl->AddLine(a, c, colSolid, 1.f);
            }
            const int legSide = sel_ >= 0 && sel_ < n ? doc_.LegSide(sel_) : -1;
            const PelvisRig crig = BuildPelvisRig(s.names, s.parents.data(), n);
            if (legSide >= 0 && crig.Ok()) {
                float pts[kBoardSolidPoints][3], rad[kBoardSolidPoints];
                const int np = BoardSolidPoints(csV.data(), crig, legSide, pts, rad);
                const float deep = BoardPenetration(csV.data(), crig, legSide, cbp);
                const ImU32 colPt = theme::U32(deep > 0.3f ? theme::ColliderInside : theme::ColliderPoint);
                float up[3] = {0.f, 0.f, 1.f};
                QRotVec(cbp.q, up[0], up[1], up[2]);
                for (int i = 0; i < np; i++) {
                    ImVec2 a;
                    if (!PU(pts[i], a)) continue;
                    if (rad[i] <= 0.f) { dl->AddCircleFilled(a, 3.f, colPt); continue; }
                    const float e[3] = {pts[i][0] + up[0] * rad[i], pts[i][1] + up[1] * rad[i], pts[i][2] + up[2] * rad[i]};
                    ImVec2 c;   // the ball's size on screen, measured along the board's up
                    if (PU(e, c)) dl->AddCircle(a, std::sqrt((c.x - a.x) * (c.x - a.x) + (c.y - a.y) * (c.y - a.y)), colPt, 24, 1.f);
                }
            }
        }
    }
    for (int b = 0; b < n && !body; b++) {   // bone lines: skeleton view only
        const int p = s.parents[b];
        if (p < 0 || skip(b) || refBone(b) || refBone(p)) continue;
        ImVec2 a, c;
        if (!P(dcsV[p], a) || !P(dcsV[b], c)) continue;
        ImU32 col = (b == sel_ || p == sel_) ? kColSel : doc_.IsEditable(b) ? (doc_.TrackOf(b) ? kColTrack : kColBone) : kColLocked;
        dl->AddLine(a, c, col, 2.f);
    }
    for (int b = 0; b < n; b++) {
        if (skip(b)) continue;
        ImVec2 a;
        if (!P(dcsV[b], a)) continue;
        if (b == sel_) dl->AddCircleFilled(a, body ? 4.f : 5.f, kColSel);
        else if (doc_.IsEditable(b)) {
            if (body) {   // small dots on the body, dark rim so they read on a light surface
                if (s.names[b].find("Finger") != std::string::npos) continue;
                dl->AddCircleFilled(a, 2.6f, IM_COL32(40, 42, 50, 200));
                dl->AddCircleFilled(a, 1.6f, doc_.TrackOf(b) ? kColTrack : kColBone);
            } else dl->AddCircle(a, 3.5f, doc_.TrackOf(b) ? kColTrack : kColBone);
        }
    }
    // P6 lot 2: limb handles (click = choose the limb and its tool)
    ImVec2 limbScr[kLimbs];
    bool limbOk[kLimbs] = {};
    for (int k = 0; k < kLimbs; k++) {
        const int b = LimbBone(k);
        if (b < 0 || (k == 4 ? doc_.PelvisBone() < 0 : !doc_.IsEditable(b) && !((k == 2 || k == 3) && doc_.BoardFeetOn()))) continue;
        if (!P(dcsV[b], limbScr[k])) continue;
        limbOk[k] = true;
        const float r = k == 4 ? 8.f : 6.f;
        dl->AddCircle(limbScr[k], r, kLimbCol[k], 0, b == sel_ ? 3.f : 2.f);
        if (k == 4) dl->AddCircleFilled(limbScr[k], 3.f, kLimbCol[k]);
    }
    // v0.32: a grind's knees get their own handle (the knee turns, the foot stays on the board)
    ImVec2 kneeScr[2];
    bool kneeOk[2] = {};
    if (doc_.BoardFeetOn()) for (int sd = 0; sd < 2; sd++) {
        const int b = KneeBone(sd);
        if (b < 0 || !P(dcsV[b], kneeScr[sd])) continue;
        kneeOk[sd] = true;
        dl->AddCircle(kneeScr[sd], 6.f, kLimbCol[2 + sd], 0, b == sel_ ? 3.f : 2.f);
        dl->AddCircleFilled(kneeScr[sd], 2.f, kLimbCol[2 + sd]);
    }
    // helps (drawn, not ImGui items: nothing may catch the mouse above the rings)
    {   // UI Phase 3 / redesign step 3: what is selected and what a drag does, as a badge under the tools card
        std::string what, tool;
        ImVec4 tc;
        ToolInfo(what, tool, tc);
        const std::string txt = what + "  ·  " + tool;
        const ImVec2 ts = ImGui::CalcTextSize(txt.c_str());
        const float px = fsz * 0.6f, py = fsz * 0.22f;
        const float ty = p0.y + std::round(fsz * 0.6f) + OverlaySize("##tools").y + fsz * 0.35f;
        const ImVec2 bp(std::round(p0.x + (sz.x - ts.x) * 0.5f - px), ty);
        dl->AddRectFilled(bp, ImVec2(bp.x + ts.x + 2 * px, bp.y + ts.y + 2 * py), theme::U32(theme::Bg0, 0.80f), ts.y);
        dl->AddRect(bp, ImVec2(bp.x + ts.x + 2 * px, bp.y + ts.y + 2 * py), theme::U32(tc, 0.55f), ts.y);
        dl->AddText(ImVec2(bp.x + px, bp.y + py), U32(tc), txt.c_str());
    }
    if (doc_.HasPending() && !autoKey_) {
        char buf[160];
        snprintf(buf, sizeof(buf), "Change without key: K sets the key at %.2f s", t_);
        banners.push_back({buf, theme::Warn});
    }
    if (!doc_.HasFigure())
        banners.push_back({figErr_.empty() ? "Game animation not recorded yet: do \"" + VariantTitleUi(var_) + "\" once in game, it records itself."
                                           : "Game animation unusable (" + figErr_ + "): \"record again\", then do the move again in game.", theme::Bad});
    dl->PopClipRect();

    // manipulator (display space; back to UE component space before computing the local rotation)
    bool usingGizmo = false;
    int ikR, ikU, ikF, ikH;
    // 2026-12-07 (owner: everything opens with the handles): a back, neck or head bone picked by any route (a click, the
    // list, the timeline, the buttons) opens with its Pull handles; Rotate is one click away and stays while the same bone is kept
    if (sel_ != ikSeenSel_) {
        ikSeenSel_ = sel_;
        int a, b, c, d;
        if (sel_ >= 0 && sel_ < n && sel_ != doc_.PelvisBone() && doc_.IkHandle(sel_, a, b, c, d) == IkJoint::Spine) ikMode_ = true;
    }
    // a gesture begun while playing would start on one instant and finish on the middle one: handles off until Pause
    ImGuizmo::Enable(!(playing_ && doc_.HeldTrickPose()));
    const IkJoint ikKind = (ikMode_ && sel_ >= 0 && sel_ < n && !poseBlocked) ? doc_.IkHandle(sel_, ikR, ikU, ikF, ikH) : IkJoint::None;
    if (landLockedHere) {   // 2026-11-27: the landing part of a trick, locked (no banner popping up during playback)
        if (!playing_) banners.push_back({"The landing is locked: the game plays its own landing here. Unlock it in Clip settings to pose it.", theme::Warn});
    } else if (poseBlocked) {   // no handle: the game takes the legs back from the catch, or a locked instant
        banners.push_back({lockedHere ? "Start and end are locked to the game's pose: pose between them (Clip settings to unlock)."
                                      : "After the catch, the game takes the legs back: turn on \"Move the legs after the catch\" in Clip settings to pose them.", theme::Warn});
    } else if (sel_ >= 0 && sel_ < n && doc_.BoardLeg(sel_)) {
        // v0.32: a grind's knee or foot. The handle sets the clip's boardFeet (the foot stays on the board in game)
        const int side = doc_.LegSide(sel_);
        const bool knee = IsKneeBone(s.names[sel_]);
        int joint = -1;
        for (int b = 0; b < n; b++) if (s.names[b] == std::string(side == 0 ? "AMXX_L_" : "AMXX_R_") + (knee ? "Calf" : "Foot")) joint = b;
        if (joint >= 0) {
            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist(dl);
            ImGuizmo::SetRect(p0.x, p0.y, sz.x, sz.y);
            float view[16], proj[16], m[16];
            cam_.View(view);
            cam_.Proj(aspect, proj);
            const bool turn = !knee && !ikMode_;
            // 2026-12-05 (owner: the rings spun out of control): the turn ring is built on the turn axis itself (its X)
            // and adds the step ImGuizmo made this frame, never an absolute rotation read back from the foot
            FTr hm = dcs[joint];
            Quat ringQ = QIdent;
            float tax[3];
            float rax[3] = {0.f, 0.f, 0.f};
            if (turn && ringPinned_) {   // the gesture's own ring, unchanged until it ends
                ringQ = ringPinQ_;
                for (int k = 0; k < 3; k++) { tax[k] = ringPinTax_[k]; rax[k] = ringPinRax_[k]; }
                const FTr r = Disp(FTr{ringQ.x, ringQ.y, ringQ.z, ringQ.w, ringPinPos_[0], ringPinPos_[1], ringPinPos_[2], 0, 1, 1, 1, 0});
                hm = r;
            } else if (turn && doc_.BoardFootTurnAxis(side, t_, tax)) {
                const float x[3] = {1.f, 0.f, 0.f};
                ringQ = ShortestArc(x, tax);
                if (doc_.BoardFootRollAxis(side, t_, rax)) {   // the ring's Z along the shoe (square to the turn axis)
                    const float d = rax[0] * tax[0] + rax[1] * tax[1] + rax[2] * tax[2];
                    float z[3] = {0.f, 0.f, 1.f}, f[3] = {rax[0] - d * tax[0], rax[1] - d * tax[1], rax[2] - d * tax[2]};
                    const float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
                    if (l > 1e-3f) {
                        for (float& v : f) v /= l;
                        QRotVec(ringQ, z[0], z[1], z[2]);
                        ringQ = QNorm(QMul(ShortestArc(z, f), ringQ));
                        for (int k = 0; k < 3; k++) rax[k] = f[k];
                    }
                }
                const FTr r = Disp(FTr{ringQ.x, ringQ.y, ringQ.z, ringQ.w, cs[joint].px, cs[joint].py, cs[joint].pz, 0, 1, 1, 1, 0});
                hm.qx = r.qx; hm.qy = r.qy; hm.qz = r.qz; hm.qw = r.qw;
            }
            BoneMatrix(hm, m);
            const float given[3] = {m[12], m[13], m[14]};
            const bool ringBuilt = turn && !ringPinned_;
            const float ringAt[3] = {cs[joint].px, cs[joint].py, cs[joint].pz};
            ImGuizmo::SetGizmoSizeClipSpace(turn ? kRingSize : kArrowSize);
            // 2026-12-08: with the snap off the vertical arrow raises the foot, so the heel / toes get their own ring (Y)
            const bool riseMode = doc_.FeetRiseMode();
            const ImGuizmo::OPERATION rings = riseMode ? (ImGuizmo::ROTATE_X | ImGuizmo::ROTATE_Y | ImGuizmo::ROTATE_Z) : (ImGuizmo::ROTATE_X | ImGuizmo::ROTATE_Z);
            if (ImGuizmo::Manipulate(view, proj, turn ? rings : ImGuizmo::TRANSLATE, turn ? ImGuizmo::LOCAL : ImGuizmo::WORLD, m)) {
                if (!dragCheckpointed_) { doc_.Checkpoint(knee ? "knee" : turn ? "foot turn" : "foot"); dragCheckpointed_ = true; if (!knee && !turn) { doc_.BoardKneeLockBegin(side, t_); doc_.BoardTopHoldBegin(side, t_); } }
                const float target[3] = {m[12], -m[13], m[14]};
                bool ok = true;
                if (knee) ok = doc_.BoardKneeToward(side, target, t_);
                else if (turn) {
                    Quat qd;
                    if (MatrixRotation(m, qd)) {
                        const Quat step = QNorm(QMul(UndispQ(qd), QInv(ringQ)));
                        const float turnBy = TwistAboutDeg(step, tax);
                        const float rollBy = TwistAboutDeg(step, rax);
                        // the ring's Y (rax x tax): a turn that takes the toes up is a toe lift (BoardFeet::lift < 0)
                        const float pax[3] = {rax[1] * tax[2] - rax[2] * tax[1], rax[2] * tax[0] - rax[0] * tax[2], rax[0] * tax[1] - rax[1] * tax[0]};
                        const float pitchBy = riseMode ? TwistAboutDeg(step, pax) : 0.f;
                        // one gesture, one ring: the first step says which (2026-12-06: a roll drag must never turn)
                        const float most = std::max({std::fabs(rollBy), std::fabs(turnBy), std::fabs(pitchBy)});
                        if (!rollLock_ && most > 0.05f) rollLock_ = std::fabs(pitchBy) == most ? 3 : std::fabs(rollBy) == most ? 2 : 1;
                        if (rollLock_ == 3) doc_.BoardFootLiftBy(side, -pitchBy, t_);
                        else if (rollLock_ == 2) doc_.BoardFootRollBy(side, rollBy, t_);
                        else if (rollLock_ == 1) doc_.BoardFootTurnBy(side, turnBy, t_);
                        const BoardFeet shown = doc_.FeetAt(t_);
                        char msg[80];
                        if (rollLock_ == 3) snprintf(msg, sizeof(msg), "heel up / toes up: %.0f deg", shown.lift[side]);
                        else snprintf(msg, sizeof(msg), rollLock_ == 2 ? (riseMode ? "roll on its length: %.0f deg (at most 90)" : "roll on the edge: %.0f deg (at most 30)") : "turn flat: %.0f deg", rollLock_ == 2 ? shown.roll[side] : shown.turn[side]);
                        if (doc_.TakeBoardBlock()) snprintf(msg + strlen(msg), sizeof(msg) - strlen(msg), ", at the board");
                        if (status_ != msg) Status(msg);
                    }
                } else if (m[12] == given[0] && m[13] == given[1] && m[14] != given[2] && riseMode) {
                    // the vertical arrow: the whole foot up or down. 2026-12-10 (owner: the handles "react badly"): a free
                    // foot goes straight up as the arrow points (the rise alone follows the deck's up, sideways in a flip)
                    doc_.BoardTopHoldEnd(side);   // 2026-12-10: the vertical arrow takes a foot off the deck's top
                    ok = doc_.BoardFootFree(side, t_) ? doc_.BoardFootTo(side, target, t_) : doc_.BoardFootRiseTo(side, target, t_);
                    char msg[80];
                    snprintf(msg, sizeof(msg), "foot height: %.1f cm from the game's foot%s%s", doc_.FeetAt(t_).rise[side], doc_.TakeBoardBlock() ? ", at the board" : "",
                             doc_.TakeFootLimit() ? ", at its limit" : "");   // one message: two would overwrite each other each frame
                    if (status_ != msg) Status(msg);
                } else if (m[12] == given[0] && m[13] == given[1] && m[14] != given[2])
                    ok = doc_.BoardFootLiftTo(side, target, t_);   // the vertical arrow: heel up, or toes up going down
                else ok = doc_.BoardFootTo(side, target, t_);     // the other arrows: slide on the deck
                if (doc_.TakeTopLeft()) Status("the foot left the deck's top: it is free again");
                else if (!knee && !turn && doc_.BoardTopHeld(side) && status_ != "sliding on the deck's top (Studio)") Status("sliding on the deck's top (Studio)");
                if (!ok) Status("not possible here");
                if (doc_.TakeKneeLimit()) Status("knee locked: the foot stays one shin from its knee (untick Lock knee to go further)");
                if (doc_.TakeBoardBlock()) Status("the foot touches the board: it stops there");
                if (doc_.TakeFootLimit()) Status("the foot is at its limit (leg straight, height -80 to +40 cm or slid 80 cm): it stops there");
            }
            usingGizmo = ImGuizmo::IsUsing();
            if (usingGizmo && ringBuilt) {   // the first frame of a ring gesture: keep this ring until it ends
                ringPinned_ = true;
                ringPinQ_ = ringQ;
                for (int k = 0; k < 3; k++) { ringPinPos_[k] = ringAt[k]; ringPinTax_[k] = tax[k]; ringPinRax_[k] = rax[k]; }
            }
            ImVec2 a;
            if (P(dcs[joint], a)) dl->AddCircle(a, 9.f, kColSel, 0, 2.f);
        }
    } else if (ikKind != IkJoint::None) {
        const int joint = ikKind == IkJoint::Mid ? ikF : ikKind == IkJoint::Root ? ikU : ikH;
        const bool leg = IsLegBone(s.names[sel_]);
        const char* label = ikKind == IkJoint::Spine ? "IK spine" : ikKind == IkJoint::Mid ? (leg ? "IK knee" : "IK elbow") : ikKind == IkJoint::Root ? "IK shoulder" : (leg ? "IK foot" : "IK hand");
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(dl);
        ImGuizmo::SetRect(p0.x, p0.y, sz.x, sz.y);
        float view[16], proj[16], m[16];
        cam_.View(view);
        cam_.Proj(aspect, proj);
        BoneMatrix(dcsG[joint], m);
        ImGuizmo::SetGizmoSizeClipSpace(kArrowSize);
        if (ImGuizmo::Manipulate(view, proj, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, m)) {
            if (!dragCheckpointed_) { doc_.Checkpoint(label); dragCheckpointed_ = true; doc_.IkBegin(sel_, t_); }
            const float target[3] = {m[12], -m[13], m[14]};
            const bool body = bodyFollow_ && ikKind == IkJoint::End && !leg;   // P6 lot 2: the spine follows the hand
            if (!(body ? doc_.IkMoveHandBody(ikH, target, keepHand_, t_) : doc_.IkMoveJoint(sel_, target, keepInPlace_, keepHand_, t_))) Status("IK not possible here");
            if (doc_.TakeKneeLimit()) Status("knee locked: the foot stays one shin from its knee (untick Lock knee to go further)");
            if (doc_.TakeBoardBlock()) Status("the foot touches the board: it stops there");
        }
        usingGizmo = ImGuizmo::IsUsing();
        if (!usingGizmo && dragCheckpointed_) doc_.IkEnd();
        ImVec2 a;
        if (P(dcsG[joint], a)) dl->AddCircle(a, 9.f, kColSel, 0, 2.f);
    } else if (sel_ >= 0 && sel_ == doc_.PelvisBone() && pelvisTurn_) {   // 2026-12-06: turn the pelvis, the feet stay
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(dl);
        ImGuizmo::SetRect(p0.x, p0.y, sz.x, sz.y);
        float view[16], proj[16], m[16];
        cam_.View(view);
        cam_.Proj(aspect, proj);
        const FTr ring = Disp(FTr{0.f, 0.f, 0.f, 1.f, cs[sel_].px, cs[sel_].py, cs[sel_].pz, 0.f, 1.f, 1.f, 1.f, 0.f});
        BoneMatrix(ring, m);
        ImGuizmo::SetGizmoSizeClipSpace(kRingSize);
        if (ImGuizmo::Manipulate(view, proj, ImGuizmo::ROTATE, ImGuizmo::WORLD, m)) {
            if (!dragCheckpointed_) { doc_.Checkpoint("pelvis turn"); dragCheckpointed_ = true; }
            Quat qd;
            if (MatrixRotation(m, qd) && !doc_.PelvisRotBy(UndispQ(qd), t_)) Status("locked here: start and end follow the game's pose");
        }
        usingGizmo = ImGuizmo::IsUsing();
    } else if (sel_ >= 0 && sel_ == doc_.PelvisBone()) {   // P6 lot 2: move the pelvis, the feet stay
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(dl);
        ImGuizmo::SetRect(p0.x, p0.y, sz.x, sz.y);
        float view[16], proj[16], m[16];
        cam_.View(view);
        cam_.Proj(aspect, proj);
        BoneMatrix(dcs[sel_], m);
        ImGuizmo::SetGizmoSizeClipSpace(kArrowSize);
        if (ImGuizmo::Manipulate(view, proj, ImGuizmo::TRANSLATE, ImGuizmo::WORLD, m)) {
            if (!dragCheckpointed_) {
                doc_.Checkpoint("pelvis");
                dragCheckpointed_ = true;
                doc_.PelvisOffset(t_, pelStart_);
                pelGrab_[0] = cs[sel_].px; pelGrab_[1] = cs[sel_].py; pelGrab_[2] = cs[sel_].pz;
            }
            const float now[3] = {m[12], -m[13], m[14]};
            float v[3];
            for (int k = 0; k < 3; k++) v[k] = pelStart_[k] + now[k] - pelGrab_[k];
            doc_.SetPendingPelvis(v);
        }
        usingGizmo = ImGuizmo::IsUsing();
    } else if (sel_ >= 0 && sel_ < n && doc_.IsEditable(sel_)) {
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(dl);
        ImGuizmo::SetRect(p0.x, p0.y, sz.x, sz.y);
        float view[16], proj[16], m[16];
        cam_.View(view);
        cam_.Proj(aspect, proj);
        // 2026-11-25 FIX (user: a thigh spun in every direction, the foot ran away): the rings turn the pose before the
        // pelvis offset. With an offset, its leg re-solve (feet kept) rewrites thigh and calf: measured after it, every
        // frame of the gesture fought it. Rotations only differ on the legs; the rings stay where the bone is shown.
        std::vector<FTr> csR;
        doc_.RingPose(t_, csR, doc_.IsTrickClip());
        FTr ring = Disp(csR[sel_]);
        ring.px = dcsG[sel_].px; ring.py = dcsG[sel_].py; ring.pz = dcsG[sel_].pz;
        BoneMatrix(ring, m);
        ImGuizmo::SetGizmoSizeClipSpace(kRingSize);
        if (ImGuizmo::Manipulate(view, proj, ImGuizmo::ROTATE, worldMode_ ? ImGuizmo::WORLD : ImGuizmo::LOCAL, m)) {
            if (!dragCheckpointed_) { doc_.Checkpoint("rotation"); dragCheckpointed_ = true; }
            Quat qd;
            if (MatrixRotation(m, qd)) {
                const Quat q = UndispQ(qd);
                const int p = s.parents[sel_];
                const Quat parentQ = p >= 0 ? TrQ(csR[p]) : QIdent;
                doc_.SetPending(sel_, QMul(QInv(parentQ), q));
            }
        }
        usingGizmo = ImGuizmo::IsUsing();
    }
    if (!usingGizmo) {
        dragCheckpointed_ = false; rollLock_ = 0; ringPinned_ = false; doc_.BoardKneeLockEnd();
    }

    // ImGuizmo remembers where its last handle was: it only counts when a handle was drawn this frame (else, once nothing
    // is selected, clicks there would be ignored)
    const bool handleShown = !landLockedHere && !poseBlocked && ((sel_ >= 0 && sel_ < n && doc_.BoardLeg(sel_)) || ikKind != IkJoint::None || (sel_ >= 0 && sel_ == doc_.PelvisBone()) || (sel_ >= 0 && sel_ < n && doc_.IsEditable(sel_)));
    if (hovered && camDrag_ < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !(handleShown && ImGuizmo::IsOver()) && !usingGizmo) {
        int limbHit = -1;
        float best = 11.f;
        for (int k = 0; k < kLimbs; k++) {
            if (!limbOk[k]) continue;
            const float d = std::hypot(io.MousePos.x - limbScr[k].x, io.MousePos.y - limbScr[k].y);
            if (d < best) { best = d; limbHit = k; }
        }
        std::vector<bool> selectable(n);
        for (int b = 0; b < n; b++) selectable[b] = doc_.IsEditable(b) || b == doc_.PelvisBone() || (doc_.BoardFeetOn() && doc_.LegSide(b) >= 0);
        const int hit = limbHit >= 0 ? -1 : PickBone(cam_, aspect, dcsV, selectable, sz.x, sz.y, io.MousePos.x - p0.x, io.MousePos.y - p0.y);
        int kneeHit = -1;
        for (int sd = 0; sd < 2; sd++) {
            if (!kneeOk[sd]) continue;
            const float d = std::hypot(io.MousePos.x - kneeScr[sd].x, io.MousePos.y - kneeScr[sd].y);
            if (d < best) { best = d; kneeHit = sd; limbHit = -1; }
        }
        if (kneeHit >= 0) SelectKnee(kneeHit);
        else if (limbHit >= 0) SelectLimb(limbHit);
        else if (hit >= 0) sel_ = hit;
        else if (sel_ >= 0) {
            const int any = PickBone(cam_, aspect, dcsV, std::vector<bool>(n, true), sz.x, sz.y, io.MousePos.x - p0.x, io.MousePos.y - p0.y);
            if (any >= 0 && IsLegBone(s.names[any]) && !doc_.IsTrickClip() && !doc_.BoardFeetOn()) Status("legs can only be edited in a trick clip (the feet stay on the board)");
            // 2026-11-27: a click in the void deselects. On the body (or, in the skeleton view, near a bone) it does not:
            // that is a click that missed a joint, not the void
            const float cx = io.MousePos.x - p0.x, cy = io.MousePos.y - p0.y;
            bool onBody = any >= 0 && !skip(any) && !refBone(any);   // the hidden board and floor bones do not count
            if (!onBody && body) onBody = PointOnMesh(cam_, aspect, body_, sz.x, sz.y, cx, cy);
            else if (!onBody) for (int b = 0; b < n && !onBody; b++) {
                const int p = s.parents[b];
                if (p < 0 || skip(b) || refBone(b) || refBone(p)) continue;
                ImVec2 a, e;
                if (!P(dcsV[p], a) || !P(dcsV[b], e)) continue;
                const float dx = e.x - a.x, dy = e.y - a.y, len = dx * dx + dy * dy;
                const float k = len > 1e-6f ? std::clamp(((io.MousePos.x - a.x) * dx + (io.MousePos.y - a.y) * dy) / len, 0.f, 1.f) : 0.f;
                onBody = std::hypot(io.MousePos.x - a.x - dx * k, io.MousePos.y - a.y - dy * k) < 10.f;
            }
            if (!onBody) sel_ = -1;
        }
    }
    // banners, bottom left, stacked upwards (left of the camera card)
    {
        const float m = std::round(fsz * 0.6f), px = fsz * 0.7f, py = fsz * 0.4f;
        // redesign step 8: with the Library drawer open, start right of it (it covers the left of the stage)
        const float x0 = drawer_ ? std::max(p0.x, L.lib.x + L.lib.w + L.gap) : p0.x;
        const float maxW = std::max(fsz * 8.f, p0.x + sz.x - x0 - OverlaySize("##camera").x - m * 3.f - px * 2.f - fsz * 0.2f);
        float y = p0.y + sz.y - m;
        dl->PushClipRect(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), true);
        for (const Banner& bn : banners) {
            const ImVec2 ts = ImGui::CalcTextSize(bn.text.c_str(), nullptr, false, maxW);
            const ImVec2 q0(x0 + m, y - ts.y - py * 2.f), q1(q0.x + fsz * 0.2f + ts.x + px * 2.f, y);
            dl->AddRectFilled(q0, q1, theme::U32(theme::Bg0, 0.88f), fsz * 0.4f);
            dl->AddRectFilled(q0, ImVec2(q0.x + fsz * 0.2f, q1.y), theme::U32(bn.col), fsz * 0.4f, ImDrawFlags_RoundCornersLeft);
            dl->AddText(nullptr, 0.f, ImVec2(q0.x + fsz * 0.2f + px, q0.y + py), theme::U32(bn.col), bn.text.c_str(), nullptr, maxW);
            y = q0.y - fsz * 0.35f;
        }
        dl->PopClipRect();
    }
    StageOverlays(p0, sz);   // redesign step 3: the floating tools, last (above the view)
    if (cardShown) InspectorCard(ImVec2(p0.x + sz.x, pp0.y + cardM), cardW, psz.y - 2.f * cardM);   // redesign step 4
    ImGui::End();
}
