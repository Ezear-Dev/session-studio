// Session Studio -- the editing document: skeleton, original animation of a move, edited clip,
// pending changes, undo/redo. No dependency on the interface: tested outside the game by asn_tests.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "../../SessionAnimLoader/Native/src/clip.h"
#include "../../SessionAnimLoader/Native/src/figure.h"
#include "../../SessionAnimLoader/Native/src/mirror.h"
#include "../../SessionAnimLoader/Native/src/pelvis.h"
#include "../../SessionAnimLoader/Native/src/skeleton.h"
#include "../../SessionAnimLoader/Native/src/trick.h"

// Legacy figure numbers (P4-P5): kept for older callers and tests. P6 works with FigureVariant.
enum LegacyFigure { FIG_Manual = 0, FIG_NoseManual = 1, FIG_Kickflip = 2, FIG_Count = 3 };
FigureVariant LegacyVariant(int figure);   // Manual / NoseManual / KickFlip, normal stance, regular feet
// the variant a clip was made for (first state, its trick, its first stance, its feet ; feet Any -> regular)
FigureVariant VariantOfClip(const Clip& c);
// trigger of a new clip made for this variant: only this variant (state, trick, stance, feet), no goofy mirror
void SetClipVariant(Clip& c, const FigureVariant& v);

// Editable bones: the upper body (Spine1-3, Neck, Head, Clavicle, UpperArm, Forearm, Hand, fingers).
bool IsEditableBone(const std::string& name);
// 2026-11-25 landing sync: the frames of a trick figure after the ground contact (phase 5), as a figure of their own
// starting at 0 (the base of a landing clip). false if the figure has no ground tail (old recording).
bool GroundTailFigure(const FigureRec& trick, FigureRec& out);
// the old lot 5 landing part of a trick clip split in two: air = the clip up to its ground (landing fields dropped),
// land = the keys after the ground, shifted to start at 0, as a landing clip of the same trick, stance, feet and mode.
// false if the clip has no landing part.
bool SplitLandingPart(const Clip& trick, Clip& air, Clip& land);
// one-time conversion of a trick clip to the landing sync (asn_tests --convert-landing): air = the clip with the markers
// of its figure (m, may be !ok), cut at the ground; land = the keys that were after the ground (old landing part, or a
// clip longer than its air part), hasLand = there were such keys. false if nothing changes (not a trick clip, or
// already converted with the same markers and nothing after the ground).
bool ConvertForLandingSync(const Clip& in, const TrickMarkers& m, Clip& air, Clip& land, bool& hasLand);
// lot 5: clear name of a bone for the timeline ("AMXX_L_Forearm" -> "L Forearm", "AMXX_Spine3" -> "Upper back")
std::string BoneLabel(const std::string& name);
// 2026-11-26: every variant (stance x feet) of a trick clip has an enabled landing clip of that trick among `clips`
// (a generic landing clip does not count). missing: the variants without one ("switch regular, ..."), "" if none.
bool LandingCoversAllVariants(const Clip& trick, const std::vector<const Clip*>& clips, std::string& missing);

// IK handle: hand or foot, elbow or knee, shoulder
// Spine (2026-12-06): the back (Spine1-3, the neck base is pulled) or the neck and head (the head is pulled)
enum class IkJoint { None, End, Mid, Root, Spine };

// 2026-12-10 (owner: "the rings follow the tilt of the sole"): one square frame for the rings of a foot, taken from the
// sole as SHOWN (after turn, roll and lift). ring (component space): X = the sole's normal, Z = the shoe's length
// (ankle -> toe flattened on the sole), Y = Z x X. cs: the pose shown; game: the same instant without the foot moves,
// which says which way the foot bone's X points (turnSign: +1 up out of the sole, -1 into it; it differs between feet,
// and a turn value turns about that bone axis). From the game's foot, never the edited one: rolled near 90 deg the
// edited sole's side is not decided (pelvis.cpp, SoleSignScope). false: no toe bone, or the shoe along its own normal
bool FootRingFrame(const FTr* cs, const FTr* game, const PelvisRig& r, int side, Quat& ring, float& turnSign);

class EditorDoc {
public:
    // chargement
    bool LoadSkeleton(const std::string& json, std::string& err);
    // sets the clip trigger to the move; clip without tracks: all NewClip settings (name and file kept);
    // clip with tracks and a trick move: loop = false (duration and fades kept)
    bool LoadFigure(const std::string& json, const FigureVariant& v, std::string& err);
    bool LoadFigure(const std::string& json, std::string& err);   // legacy: the variant is taken from the file's figure name
    void ClearFigure(const FigureVariant& v);        // move not recorded (yet): origin = identity; same clip settings as LoadFigure
    void ClearFigure(int figure) { ClearFigure(LegacyVariant(figure)); }
    const FigureVariant& Variant() const { return variant_; }
    // P6: local position recorded for this bone at t (pelvis, board); false if the figure has none
    bool OriginPos(int bone, float t, float out[3]) const;
    void OriginPose(float tOrigin, std::vector<FTr>& out) const;   // original animation at tOrigin (time), component space
    // 2026-12-10: the game's own landing (locked) at t, with its trick's end fading out over the trick's blend-out (as in game)
    void LockedLandingPose(float t, const EditorDoc& trick, std::vector<FTr>& out) const;
    // 2026-11-27: the game's visible board, recorded with the move; false when the recording (or its dismount part)
    // has none. OriginBoard follows the time rule of OriginPose, BoardAt the one of ComponentPose.
    bool HasRealBoard() const { return HasFigure() && !fig_.board.empty() && fig_.board.size() == fig_.times.size(); }
    bool OriginBoard(float tOrigin, BoardPose& out) const;
    bool BoardAt(float t, BoardPose& out) const;
    // The deck can be turned round by an earlier trick (a shove-it): the game keeps it so, the skeleton's board bone does
    // not turn. The drawn board only differs by its nose mark, so the mark goes to the end the animation calls the front
    // on the first frame, once for the whole recording. Done by LoadFigure; to be done on a recording before cutting it.
    void FaceBoardForward(FigureRec& rec) const;
    bool HasSkeleton() const { return !skel_.names.empty(); }
    bool HasFigure() const { return fig_.bones > 0; }
    int FigureIndex() const;   // legacy number of the variant, -1 if it is none of the three old figures
    float FigureDuration() const { return fig_.times.empty() ? 0.f : fig_.times.back(); }
    int BoneCount() const { return (int)skel_.names.size(); }
    // upper body, and the legs in a trick clip; in a looping clip, the legs stay locked
    bool IsEditable(int bone) const {
        return bone >= 0 && bone < (int)editable_.size() && editable_[bone];   // 2026-12-10: legs are never keyed (feet follow the game)
    }
    // 2026-11-25: the first key put after t = 0 also keys the start with the game's pose (off only in old tests)
    bool autoStartKey = true;
    // "Lock knee" (2026-12-07, a studio setting, not saved in the clip): moving a foot leaves its knee where it is
    bool lockKnee = false;
    // 2026-12-10 (owner: move the feet freely round the board, never through it): a foot handle stops where the shoe
    // touches the board (BoardPenetration, board_mesh.h); a seated foot is held by the seating as before. Studio only
    bool footCollide = true;
    bool TakeBoardBlock() { const bool b = blockedByBoard_; blockedByBoard_ = false; return b; }   // a foot stopped at the board
    bool TakeFootLimit() { const bool b = footAtLimit_; footAtLimit_ = false; return b; }   // a dragged foot stopped at its rise / slide limit
    bool TakeKneeLimit() { const bool b = kneeLimited_; kneeLimited_ = false; return b; }   // the foot could not go there
    void BoardKneeLockEnd() { lockSet_[0] = lockSet_[1] = false; holdTop_[0] = holdTop_[1] = false; }
    // 2026-12-10 (owner: put a foot on the board, slide it on it, take it off; per foot, from the pose being edited, never
    // from the clip's kind). Studio only: the clip stores the same values as any foot move; in game the mod plays them
    // from the game's foot (no collision there), so a contact made here is not guaranteed in game.
    enum class FootContact { None, Free, Touching, OnTop, Seated };
    // Seated: the game's sole seats this foot here (the mod lays it on the deck). Else, measured on the EDITED pose against
    // the recorded board: OnTop (SoleOnDeckTop), Touching (edge, underside, truck or wheel: within 0.5 cm), Free
    FootContact BoardFootContact(int side, float t) const;
    // "Put on the board": turns the foot so its sole is parallel to the deck's surface there (toe heading kept as nearly
    // as its turn, roll and heel / toes values allow) and lowers it onto it; nothing else moves. true when something was
    // stored, why then saying what is left (not flat, still over the deck); false + why when nothing changed (not over
    // the deck, sole facing away). The caller takes the undo checkpoint
    bool BoardFootSetDown(int side, float t, const char** why = nullptr);
    // a slide gesture that starts with the sole on the deck's top keeps it there (the rise re-solved each step), until the
    // gesture ends (BoardKneeLockEnd), the vertical arrow takes it off (BoardTopHoldEnd) or the sole leaves the deck
    void BoardTopHoldBegin(int side, float t) { if (side >= 0 && side < 2) holdTop_[side] = BoardFootContact(side, t) == FootContact::OnTop; }
    void BoardTopHoldEnd(int side) { if (side >= 0 && side < 2) holdTop_[side] = false; }
    bool BoardTopHeld(int side) const { return side >= 0 && side < 2 && holdTop_[side]; }
    bool TakeTopLeft() { const bool b = topLeft_; topLeft_ = false; return b; }   // a held foot left the deck's top
    void BoardKneeLockBegin(int side, float t);   // a board handle's gesture starts: remember where the knee is
    bool IsTrickClip() const { return (clip_.states & ST_Trick) != 0; }
    // 2026-11-25 landing sync: a landing clip (state Landing; named = the landing of one trick, edited over that
    // trick's recorded ground tail).
    bool IsLandingClip() const { return (clip_.states & ST_Landing) != 0 && !IsTrickClip(); }
    // 2026-12-08: a clip of those kinds whose legs are still posed by leg keys (made before): its feet do not follow the board
    bool OldLegKeys() const;
    // its leg keys become moves from the game's foot (boardFeet) giving the same pose, at their key times (a held pose: at
    // t). One undo step. worstCm: the largest ankle miss; worstDeg: the largest turn of a foot from the keyed one (turn, lift
    // and roll have limits). false if there was nothing to convert
    bool ConvertLegKeys(float t, float* worstCm = nullptr, float* worstDeg = nullptr);
    bool DeckFor(float t, BoardPose& out) const;   // the deck the feet snap to at t (snap on): the recorded one; upright rule out of a grind
    void SeatWeightsFor(float t, const BoardFeet& f, float w[2]) const { SeatWeightsAt(t, f, w); }   // the preview's seat weights (tests)
    bool BoardLeg(int bone) const;   // a leg bone of a clip on the board: moved by the board handles
    bool BoardFootRollAxis(int side, float t, float axis[3]) const;
    // the rings' frame of a foot at t (FootRingFrame on the pose shown and the game's own pose)
    bool BoardFootRingFrame(int side, float t, Quat& ring, float& turnSign) const;
    void BoardFootRollBy(int side, float deg, float t = 0.f);
    // held pose (play.hold): one pose (the keys at t = 0) applied all the time over the game's own animation; the
    // timeline only scrubs the original animation to preview it. Not for one-shot clips (tricks, landing).
    bool CanHold() const { return !IsTrickClip() && !(clip_.states & ST_Landing); }
    bool IsHold() const { return clip_.hold && CanHold(); }
    // 2026-12-07 (owner): grinds and the ground tricks are posed as ONE held pose, new clips start that way, and the
    // editor shows them at the middle of the move (never its first or last instant) except while playing
    static constexpr uint32_t kHeldTrickStates = ST_Grind | ST_Manual | ST_NoseManual | ST_Powerslide;
    // not with a ManualRatio drive (the ratio slider is the preview, time changes nothing) nor with a dismount part
    // (it is edited at its own instants on the time bar)
    bool HeldTrickPose() const {
        return IsHold() && (clip_.states & kHeldTrickStates) != 0 && EffectiveDrive() != Drive::ManualRatio && !HasDismount();
    }
    float HeldViewTime() const;   // the middle of the move, in clip time
    bool CanPlay() const { return EffectiveDrive() != Drive::ManualRatio; }
    // on: every track keeps one key at t = 0, the pose the clip had at t (same for the pelvis); off: keys kept
    void SetHold(bool on, float t);
    // instant where the keys are read: 0 for a held pose; in a time loop the end is the start again (keys at the
    // last instant go to 0, as the player sees them)
    float KeyTime(float t) const;
    // step cycle (2026-11-25): one stride [CycleStart, CycleEnd) found in the recorded figure (feet crossing), the
    // same rule as the player's live tracker; with drive Cycle, clip time t shows the figure at FigTime(t)
    bool HasCycle() const { return hasCycle_; }
    float CycleStart() const { return cycStart_; }
    float CycleEnd() const { return cycEnd_; }
    float FigTime(float t) const;
    bool LoopsInTime() const;   // keys wrap at the end (time loop or cycle), not for held / one-shot clips
    // drive actually followed: a trick clip is always driven by time from the pop (as in the player)
    Drive EffectiveDrive() const { return IsTrickClip() ? Drive::Time : clip_.drive; }
    // trick steps: one value per frame of the loaded move, empty if absent (raw values, not clamped)
    const std::vector<int>& Phases() const { return fig_.phases; }
    float PhaseStart(int phase) const;   // time of the 1st frame of this phase (clamped to 0..4), -1 if absent
    void SetLegsAfterCatch(bool on);     // v0.28, undoable
    void SetCounterLegPull(bool on);     // 2026-12-07 play.counterLegPull, undoable; the preview is unchanged
    bool LegsReleased() const { return !clip_.legsAfterCatch; }   // a trick clip gives its legs back at the catch
    float LegWeightAt(float t) const;    // leg weight of a trick clip: 1 before the catch, then 0 within 0.12 s; 1 without phases
    // 2026-11-26: a leg bone of a trick clip from the catch on: the game takes the legs back there, so it is not posed
    bool LegFrozenAt(int bone, float t) const {
        return IsTrickClip() && bone >= 0 && bone < (int)leg_.size() && leg_[bone] && LegWeightAt(t) < 0.999f;
    }
    const SkeletonFile& skeleton() const { return skel_; }
    const MirrorMap& mirror() const { return map_; }

    // clip
    void NewClip(const FigureVariant& v);
    void NewClip(int figure) { NewClip(LegacyVariant(figure)); }
    bool OpenClip(const std::string& json, const std::string& file, std::string& err);
    std::string SaveText(std::string& err) const;   // "" if the player would refuse the file
    Clip& clip() { return clip_; }
    const Clip& clip() const { return clip_; }
    bool HasLockedTracks() const;
    const Track* TrackOf(int bone) const;
    std::vector<float> KeyTimes(int bone /* -1 = tous */) const;
    void SetKeySmooth(float t, int bone /* -1 = tous */, bool smooth);

    // pose
    void SetSimulatedRatio(float r) { simRatio_ = r; }   // for a clip driven by ManualRatio
    float SimulatedRatio() const { return simRatio_; }
    Quat Origin(int bone, float t) const;            // original animation at t (looped over the recorded duration)
    Quat OriginAtRatio(int bone, float ratio) const; // original frame of the nearest ManualRatio
    Quat Edited(int bone, float t) const;            // edited pose (pending > key > origin)
    Quat OriginForClip(int bone, float t) const { return OriginFor(bone, t); }   // origin according to the clip drive
    // ghost: original animation only; raw: without the trick leg weight (base of what will become pending)
    // the pose the rotation rings are built on: as ComponentPose without the pelvis offset and its leg re-solve, the
    // pelvis turn applied rigidly above the legs (the parents the shown bones really have)
    void RingPose(float t, std::vector<FTr>& out, bool raw) const;
    // pelvis = false: without the pelvis offset and its leg re-solve (feet kept). Leg edits (rings, leg IK) are computed
    // on that pose: the re-solve rewrites thigh and calf, so measured after it a gesture fought it (2026-11-25 fix)
    void ComponentPose(float t, std::vector<FTr>& out, bool ghost, bool raw = false, bool pelvis = true) const;
    // the pose at t with these feet instead of the clip's (tests, measures)
    void ComponentPoseWithFeet(float t, const BoardFeet& f, std::vector<FTr>& out) const {
        feetOverride_ = &f;
        ComponentPose(t, out, false);
        feetOverride_ = nullptr;
    }
    // edited pose without the trick leg weight: the value a key stores; for anything that becomes a pending change
    Quat EditedRaw(int bone, float t) const;

    // editing
    bool SetPending(int bone, Quat local);           // false if the bone is locked
    bool Pending(int bone, Quat* q) const;
    bool HasPending() const { return !pending_.empty() || pelPending_; }
    void DiscardPending() {
        pending_.clear(); pelPending_ = false;
        if (rotPending_) { clip_.pelvisRot = rotBefore_; rotPending_ = false; }   // a back pull turns the pelvis too
    }
    void CommitKey(float t);
    void DeleteKeysAt(float t, int bone /* -1 = tous */);
    bool MoveKeys(float from, float to);
    void TakeOriginPose(float tOrigin, int root = -1);   // root: the bone and its descendants; -1 = the whole upper body
    void MirrorCopy(int bone, float t);
    void SetMode(Mode m);
    // P6: the clip now targets another variant (stance / feet / trick). When the body side changes (regular <-> goofy
    // looking), every track is mirrored to the other side, like the player does. The figure shown is the caller's job.
    void RetargetVariant(const FigureVariant& v);
    // P6: an empty trick clip gets a key on every editable bone at the start, the flip and the landing of the original
    // animation (the game's pose there). Nothing for a loop clip, a clip with keys, or without a figure. Returns the key count.
    int SeedKeys();
    std::vector<float> SeedTimes() const;   // the instants SeedKeys keys (start; a trick: its flip and landing too)
    std::vector<float> FeetSeedTimes() const;   // a foot's first key also keys these (a trick: start, flip, last instant)

    // hand IK: UpperArm -> Forearm -> Hand chain on the side of the given bone (arm, hand or finger)
    // also Thigh -> Calf -> Foot for a leg bone (hand = the foot), only if the foot is editable
    bool IkChain(int bone, int& upper, int& fore, int& hand) const;
    // sets as pending the rotations that bring the hand to target (UE component space); false if impossible
    // A gesture (dragging arrows or the elbow slider): IkBegin captures the base pose, each IkMoveHand starts again
    // from that base (no drift with the mouse path), IkEnd ends the gesture. Without IkBegin, the current pose is the base.
    // bone can be any bone with a handle (IkHandle); the base also covers the clavicle for the shoulder
    void IkBegin(int bone, float t);
    void IkEnd() { ikBaseHand_ = -1; ikKind_ = IkJoint::None; lockSet_[0] = lockSet_[1] = false; ikSwivelSet_ = false; }
    // IK handle of the selected bone (hand/fingers, foot/toes -> End; Forearm, Calf -> Mid; UpperArm, Clavicle -> Root;
    // the rest, and any locked bone -> None). Chain root (clavicle, -1 except Root) -> upper -> fore -> end.
    IkJoint IkHandle(int bone, int& root, int& upper, int& fore, int& end) const;
    // the bones a Spine handle turns (pelvis side first), with the most each may turn, and the joint pulled
    bool SpineChain(int bone, std::vector<int>& chain, std::vector<float>& maxDeg, int& end) const;
    // a gesture on the handle of bone (same cycle as IkMoveHand). keepEndInPlace: the hand/foot stays in place;
    // keepEndOrientation: it keeps its orientation (component space). false if impossible (nothing becomes pending).
    bool IkMoveJoint(int bone, const float target[3], bool keepEndInPlace, bool keepEndOrientation, float t);
    // sets as pending the rotations that bring the hand to target (UE component space); elbowDeltaDeg: elbow rotation
    // around the shoulder -> target axis, relative to the gesture; false if impossible
    bool IkMoveHand(int hand, const float target[3], float elbowDeltaDeg, bool keepHandWorld, float t);

    // P6 lot 2: pelvis offset (cm, UE component space): the pelvis and the upper body move, the feet stay (legs re-solved)
    int PelvisBone() const { return rig_.Ok() ? rig_.pelvis : -1; }
    // 2026-12-06: pelvis rotation (rotation vector, degrees), written straight into the clip's keys (one key at 0 when
    // held). false: no pelvis, or a locked instant. PelvisRotBy turns by one more step (component space)
    void PelvisRot(float t, float out[3]) const;
    bool SetPelvisRot(const float rot[3], float t);
    bool PelvisRotBy(Quat step, float t);
    void PelvisOffset(float t, float out[3]) const;        // pending offset, else the clip's pelvis keys at t
    bool SetPendingPelvis(const float v[3]);               // false without a pelvis rig
    bool PendingPelvis(float out[3]) const;
    // P6 lot 2: arm IK whose spine and clavicle follow when the target is out of reach (hand handle only)
    bool IkMoveHandBody(int hand, const float target[3], bool keepHandWorld, float t);
    // v0.32 "feet on the board" (grind clips): the handles set the clip's boardFeet, never leg keys. LegSide: 0 / 1 for
    // a thigh, calf, foot or toe of that side, else -1. Each Board* call measures on the pose without that change and
    // writes the clip value (the caller takes the undo checkpoint); false if nothing could be measured.
    // 2026-12-08: also with the snap off in the kinds whose feet follow the game (FeetFollowGame)
    bool BoardFeetOn() const { return FeetOnBoardKind(clip_.states) && (clip_.boardFeet.snap || FeetFollowGame(clip_.states)) && rig_.Ok(); }
    // the board handles move the feet from the game's foot without seating them on the deck: the foot may rise off it
    // 2026-12-08: in the kinds whose feet follow the game each foot is seated by itself (automatic), so always
    bool FeetRiseMode() const { return BoardFeetOn() && FeetFollowGame(clip_.states); }
    int LegSide(int bone) const;
    // the settings at t (keys when the clip has them, see Clip::feetA). Held clips keep one value; else the handles key it
    BoardFeet FeetAt(float t) const { return EvalBoardFeet(clip_, KeyTime(t), LoopsInTime()); }
    // keys of this bone may be moved and deleted (a grind's leg keys with the snap on too)
    bool KeyEditable(int b) const { return b >= 0 && b < BoneCount() && (IsEditable(b) || EditableName(skel_.names[b])); }
    // the foot bone carries the timeline row of its side's board feet keys
    bool HasFeetRow(int b) const { for (int s = 0; s < 2; s++) if (rig_.Ok() && b == rig_.foot[s] && !clip_.feetA[s].empty()) return true; return false; }
    // its keys belong to it on the timeline (a grind's leg: also its side's board feet keys)
    bool KeySelectable(int b) const { return IsEditable(b) || KeyEditable(b) || HasFeetRow(b) || (BoardFeetOn() && LegSide(b) >= 0); }
    void ResetFeet();   // the game's feet: board settings, their keys and the leg keys removed (one undo step)
    bool BoardKneeToward(int side, const float target[3], float t);
    bool BoardKneeSet(int side, float deg, float t);   // the same knee turn by its value (inspector slider)
    bool BoardFootTo(int side, const float target[3], float t);
    bool BoardFootFree(int side, float t) const;   // 2026-12-10: the seating leaves this foot free here (its arrows move it as they point)
    bool BoardFootTurnTo(int side, Quat footComp, float t);
    // 2026-12-05 (owner: the rings spun out of control): the ring is built on the turn axis and adds its own step each
    // frame; the heel / toes follow the height of the Pull handle's vertical arrow
    bool BoardFootTurnAxis(int side, float t, float axis[3]) const;   // on the pose shown
    void BoardFootTurnBy(int side, float deg, float t = 0.f);
    bool BoardFootLiftTo(int side, const float target[3], float t);
    // 2026-12-08, FeetRiseMode: the whole foot up or down along its sole's normal (BoardFeet::rise), toward the target's
    // height; and the heel / toes by a step (a ring then, the vertical arrow being the rise)
    bool BoardFootRiseTo(int side, const float target[3], float t);
    void BoardFootLiftBy(int side, float deg, float t = 0.f);

    // per-bone timeline: one row per animated bone, hands + fingers grouped
    struct KeyRow { std::string label; std::vector<int> bones; int primary; };
    std::vector<KeyRow> KeyRows(bool allEditable) const;
    std::vector<float> KeyTimesBones(const std::vector<int>& bones) const;
    bool MoveKeysBones(const std::vector<int>& bones, float from, float to);   // false on collision or out of the duration
    void DeleteKeysBones(const std::vector<int>& bones, float t);

    // ---------------------------------------------------------------- lot 5
    // a new trick figure goes on 2 s after the ground (phase 5; 0.8 s before 2026-11-26): that tail is what landing clips are edited over
    float GroundAt() const;               // figure time of the ground contact, -1 if the figure has no ground part
    float GroundTail() const;             // seconds recorded after the ground (0 if none)
    // ---------------------------------------------------------------- landing sync (2026-11-25)
    // markers of the game's events in the loaded trick figure (written into the clip at save, see trick_sync.h)
    TrickMarkers Markers() const;
    // a clip saved with the old lot 5 landing part (play.landing): the editor no longer edits it, see SplitLandingPart
    bool HasOldLandingPart() const { return IsTrickClip() && clip_.landing > 0.f; }
    // an empty landing clip starts where the trick clip ends: start keys = the trick clip at its ground marker (same
    // mode), end keys = the game's pose (the landing fades back to the game). keepKeys false: the keys are replaced.
    // Returns the key count (0: nothing to take, or the clip has keys and keepKeys).
    int SeedLandingFromTrick(const Clip& trick, bool keepKeys = true);
    // 2026-11-27, one timeline: this landing starts exactly as the trick is SEEN at its end (keyed changes; legs the
    // trick gave back after the catch count as the game's). Called again after every change: writes only the keys at 0
    // (a part it adds also gets a game's-pose key at the end), adds no undo step: undoing the trick brings the landing
    // back with it. While linked, 0 is a locked instant of the landing. True if the landing changed.
    bool LinkStartToTrick(const EditorDoc& trick);
    void UnlinkStart() { startLinked_ = false; linkSeatW_[0] = linkSeatW_[1] = linkTrust_ = -1.f; }
    bool StartLinked() const { return startLinked_ && IsLandingClip(); }
    // interpolation of a key: 0 smooth, 1 linear, 2 constant (step)
    enum Interp { IP_Smooth = 0, IP_Linear = 1, IP_Step = 2 };
    void SetKeyInterp(float t, int bone /* -1 = all */, int interp);
    int KeyInterp(float t, int bone /* -1 = first found */) const;   // -1 if no key there
    // timeline rows grouped by limb (Head, Chest, L Arm, L Hand..., L Leg..., Pelvis): a group row shows the keys of
    // all its bones; its children are one row per bone (fingers: one row per finger), with clear names
    struct KeyGroup { std::string id, label; std::vector<int> bones; std::vector<KeyRow> children; };
    std::vector<KeyGroup> KeyGroups(bool allEditable) const;
    // 2026-11-27 (one timeline, two files): the rows of both parts as one list, the same whichever part is open, so the
    // timeline does not change when the playhead crosses the ground contact. Groups in the usual order, rows by bone.
    static std::vector<KeyGroup> MergeKeyGroups(const std::vector<KeyGroup>& a, const std::vector<KeyGroup>& b);
    std::string GroupOfBone(int bone) const;   // id of the group holding this bone ("armL", "pelvis"...), "" if none

    // ---------------------------------------------------------------- dismount part of a riding clip (2026-11-25)
    // the game's dismount (figure Dismount_<stance>_<feet>, recorded the first time the feet leave the board); shown
    // after the loop of a riding clip that has a dismount part
    bool LoadDismountFigure(const std::string& json, std::string& err);
    void ClearDismountFigure() { dis_ = FigureRec{}; }
    bool HasDismountFigure() const { return dis_.bones > 0 && !dis_.times.empty(); }
    float DismountFigureDuration() const { return dis_.times.empty() ? 0.f : dis_.times.back(); }
    bool CanDismount() const { return (clip_.states & ST_Riding) != 0 && !IsTrickClip(); }
    bool HasDismount() const { return CanDismount() && clip_.dismount > 0.f && clip_.dismount < clip_.duration; }
    bool InDismount(float t) const { return HasDismount() && t >= LoopLength(clip_) - 1e-3f; }
    // on: the clip gets a dismount part of len s after its loop (start key = the loop's pose at 0, end key = the game's
    // pose, so by default the riding pose fades out over the dismount); off: the part and its keys are removed.
    // false if on without a recorded dismount.
    bool SetDismountPart(bool on, float len);

    // ---------------------------------------------------------------- shoulder (2026-11-25)
    // The game mesh has no twist bones: an upper arm raised far above the shoulder by itself, or rolled on its own axis,
    // crushes the shoulder skin in game (the editor only shows bones). Measured on the edited pose at t, side 0 L / 1 R.
    struct ShoulderInfo {
        bool ok = false;
        float elevation = 0.f;    // deg between the upper arm and the torso's down axis (0 hanging, 90 level, 180 up); the warning counts it minus the clavicle raise
        float twistUpper = 0.f;   // deg of roll of the upper arm on its own axis, relative to the game's pose
        float twistFore = 0.f;    // same for the forearm
        float clavRaise = 0.f;    // deg the clavicle is raised relative to the game's pose
        bool warn = false;        // likely to deform in game
    };
    static constexpr float kShoulderStart = 60.f;   // deg of elevation from which the clavicle takes a share
    static constexpr float kShoulderShare = 0.35f;  // share of the elevation above kShoulderStart given to the clavicle
    static constexpr float kShoulderMax = 30.f;     // deg, clavicle raise cap
    static constexpr float kWarnElevation = 100.f, kWarnTwist = 35.f;
    ShoulderInfo Shoulder(int side, float t) const;
    int ArmSide(int bone) const;   // 0 / 1 for a clavicle, arm, forearm, hand or finger bone, -1 otherwise
    // Puts in pending: the clavicle raised (natural shoulder rhythm) and, with reduceTwist, the elbow turned around the
    // shoulder -> hand axis to the place where the upper arm rolls least, and half the forearm roll moved to the wrist.
    // The hand keeps its position and orientation. false if the arm cannot be solved (nothing changed).
    bool FixShoulder(int side, float t, bool clavicle, bool reduceTwist);

    // ---------------------------------------------------------------- copy / paste (2026-11-26), inside the open clip
    // The clipboard holds MY CHANGE (key values), not the game's pose. It is emptied when another clip or variant is
    // opened, or when the mode changes.
    struct KeyRef { std::vector<int> bones; float t; };   // a timeline key: bones of its row (empty = "All"), time
    struct PasteResult { int pasted = 0, outOfClip = 0, refused = 0; };
    // the change at t of the part root and what it carries (-1 = whole body, pelvis offset included; the pelvis bone
    // = the pelvis offset only). Only parts with keys (or a pending change) are taken. Returns the parts copied.
    int CopyPose(float t, int root);
    // the keys at those rows and times (values and interpolation). Returns the keys copied.
    int CopyKeys(const std::vector<KeyRef>& keys);
    // a pose is keyed at t like a normal key (other keyed instants keep their pose); keys keep their spacing and
    // interpolation, the first one at t, snapped to frames, replacing keys there; keys past the end are skipped.
    // One undo step if something changed. Nothing is pasted while a change is pending (refused = everything).
    PasteResult Paste(float t);
    bool CanPaste() const { return clipKind_ != CB_None; }
    bool ClipboardHasKeys() const { return clipKind_ == CB_Keys; }
    void ClearClipboard() { clipKind_ = CB_None; cbPose_.clear(); cbKeys_.clear(); cbHasPel_ = false; cbHasRot_ = cbHasFoot_[0] = cbHasFoot_[1] = false; }
    // 2026-11-27: the clipboard follows the playhead from one part of the two-part timeline to the other
    void TakeClipboard(EditorDoc& from);

    // ---------------------------------------------------------------- ends of trick and landing clips (2026-11-26)
    // Add mode trick and landing clips only (Replace, loops, held poses, dismount parts: never an issue).
    // A part "differs from the game's pose" by more than kEndDeg degrees, the pelvis by more than kEndCm cm.
    static constexpr float kEndDeg = 3.f, kEndCm = 1.f;
    struct EndIssue {
        enum Kind { TrickEndNoLanding, LandingEndNotBack, LandingStartMismatch, StartNotGame /* LockPreview only */ };
        Kind kind = TrickEndNoLanding;
        std::vector<int> bones;   // the parts concerned (bone indices)
        bool pelvis = false;      // the pelvis offset too
        float maxDeg = 0.f, maxCm = 0.f;
        float t = 0.f;            // the instant concerned (end of the clip, or 0 for the landing start)
    };
    // trick clip: its end, unless the trick has a landing for all its variants (legs ignored: the game takes them back
    // 0.12 s after the catch). Landing clip: its end, and its start against linkedTrick's end (its trick clip, may be null).
    std::vector<EndIssue> EndIssues(const Clip* linkedTrick, bool hasLandingForAllVariants) const;
    // end issues: a game-pose key at the end for the listed parts; start mismatch: the trick's end for the listed parts.
    // One undo step. false if nothing changed.
    bool FixEndIssue(const EndIssue& e, const Clip* linkedTrick);

    // ---------------------------------------------------------------- locked start and end (2026-11-26, task 3)
    // Add mode trick and landing clips (LockAvailable). The switch is the extra root field "lockEnds" of the file
    // (missing = off: clips made before; new trick and landing clips: on). Locked instant = the game's pose there.
    //   trick:   start locked; end locked unless the trick has a landing clip for all its variants (SetHasLandingCover)
    //   landing: start free (it continues the trick); end locked
    // A trick that loses its landing cover while its end is posed keeps that pose (nothing is erased, the end warning
    // shows); its end locks again once it is back within kEndDeg / kEndCm (the fix button does that).
    // Legs are never locked at the end of a trick clip (the game takes them back from the catch).
    bool LockEnds() const;
    // one undo step. on: the locked instants are reset to the game's pose (LockPreview tells what changes)
    void SetLockEnds(bool on);
    bool LockAvailable() const { return clip_.mode == Mode::Additive && (IsTrickClip() || IsLandingClip()); }
    void SetHasLandingCover(bool on) { landCover_ = on; }   // changes no key
    bool HasLandingCover() const { return landCover_; }
    bool StartLocked() const;
    bool EndLocked() const;
    bool LockedAt(float t) const;     // t is a locked instant (start or end)
    // what turning the lock on would reset: StartNotGame (t = 0) and the end kind (t = end), the parts that are posed there
    std::vector<EndIssue> LockPreview() const;
    // locked instants back to the game's pose. Every key writer calls it last (inside the caller's undo step).
    void ApplyEndLock();
    // clip length (>= 0.1 s); with the end locked, the end key moves with the end (no zero key left in the middle)
    void SetDuration(float d);

    // undo / redo (at most 200 steps)
    struct State { Clip clip; std::map<int, Quat> pending; bool pelPending = false; float pel[3] = {0, 0, 0}; };
    State SaveState() const { State s{clip_, pending_, pelPending_}; for (int k = 0; k < 3; k++) s.pel[k] = pel_[k]; return s; }
    // pushes a state captured BEFORE a change (an ImGui slider changes the value on the very activation frame)
    void CheckpointState(const State& before, const char* label);
    void Checkpoint(const char* label);
    bool Undo();
    bool Redo();
    const char* UndoLabel() const;
    const char* RedoLabel() const;   // UI Phase 1: shown on the Redo button ("" if nothing to redo)
    bool CanUndo() const { return !undo_.empty(); }
    bool CanRedo() const { return !redo_.empty(); }

private:
    void MergeLoopEnd();
    void ComputeCycle();
    bool hasCycle_ = false;
    float cycStart_ = 0.f, cycEnd_ = 0.f;   // time loop: keys at the last instant go to 0 (the same instant of the loop)
    struct Snap { Clip clip; std::map<int, Quat> pending; std::string label; bool pelPending = false; float pel[3] = {0, 0, 0}; };
    Snap MakeSnap(const char* label) const;
    void Restore(Snap& s);
    Quat OriginFor(int bone, float t) const;   // origin according to the clip drive (time or simulated ManualRatio)
    int TrackIndex(int bone) const;
    Quat PoseNoPending(int bone, float t, const Quat& origin) const;   // raw edited pose, without pendings, for a given origin
    Quat KeyFor(int bone, int track, Quat pose, float t) const;        // key that gives pose back (track = -1: weight 1)
    Quat KeyForOrigin(const Quat& origin, int track, Quat pose) const;
    void SetClipForFigure();   // rules shared by LoadFigure and ClearFigure
    void ApplyFigureDefaults(Clip& c, const FigureVariant& v) const;   // trigger, mode, loop, duration, fades of the move
    // (a grind's leg keys are the user's whether the snap is on or off: shown, moved and deleted either way)
    // leg tracks stay locked unless the legs are editable. 2026-12-10: a board kind never keys legs any more (its feet
    // follow the game), so an older clip's leg tracks there are locked too ("all" never deletes them; Convert replaces them)
    bool EditableName(const std::string& n) const { return IsEditableBone(n); }
    // the position-like key lists that belong to bone (-1 = all): pelvis offset, board feet of its leg
    std::vector<std::vector<PosKey>*> PosLists(int bone);
    std::vector<const std::vector<PosKey>*> PosLists(int bone) const;
    void StoreFeet(int side, float t, const BoardFeet& f);
    // footCollide: f, or the last values on the way from the stored ones to f before the shoe goes into the board
    BoardFeet BlockedByBoard(int side, float t, const BoardFeet& f) const;
    bool BoardSlideTo(int side, const float target[3], float t);   // the slide that brings the ankle nearest the target
    bool SeatLockedKnee(int side, const float want[3], float t);   // "Lock knee" on a foot on the board; false: missed
    float lockKnee_[2][3] = {};           // the knee to keep, per side, during a board gesture
    bool lockSet_[2] = {false, false};
    bool kneeLimited_ = false;
    mutable bool blockedByBoard_ = false;
    bool footAtLimit_ = false;
    bool holdTop_[2] = {false, false};   // BoardTopHoldBegin
    bool topLeft_ = false;
    // the rise that keeps the sole on the deck's top with w's other values (holdTop_); false (and the hold ends) when the
    // sole is not over the deck's top any more or the leg cannot reach it
    bool KeepOnTop(int side, float t, BoardFeet& w);
    // the rise in [lo, hi] nearest w's whose edited sole is on the deck's top (gap 0), or the highest one at the lowest
    // the foot can go (the mod's floor over the deck, the leg's reach); true when that is on the top (SoleOnDeckTop).
    // rise: unchanged when the sole is not over the deck; gapOut: the gap at rise
    bool RiseOntoTop(int side, float t, const BoardFeet& w, float lo, float hi, float& rise, float* gapOut = nullptr) const;
    std::string setDownWhy_;   // BoardFootSetDown's message when it could not reach the top
    bool seedFeet_ = true;   // a foot's first key also keys FeetSeedTimes (off for the leg key conversion)

    SkeletonFile skel_;
    MirrorMap map_;
    std::vector<bool> editable_;
    std::vector<bool> leg_;               // leg bones
    FigureRec fig_;
    FigureRec dis_;                       // 2026-11-25: the game's dismount (riding clips)
    Quat OriginDismount(int bone, float u) const;
    bool DismountPos(int bone, float u, float out[3]) const;
    FigureVariant variant_;
    Clip clip_;
    std::map<int, Quat> pending_;
    PelvisRig rig_;                       // P6 lot 2
    mutable const BoardFeet* feetOverride_ = nullptr;   // v0.32: ComponentPose with these feet (a handle's base pose)
    // 2026-12-09: the seat weights as the player smooths them (SeatWeightsAt); noFeet_: ComponentPose without the feet
    // (the game's sole, measured for them); seatCache_: the last ones, reused only inside a handle's measuring loop
    mutable bool noFeet_ = false;
    struct SeatCache { bool ok = false; float t = 0.f; float w[2] = {-1.f, -1.f}; float trust[2] = {1.f, 1.f}; };
    mutable SeatCache seatCache_;
    void SeatWeightsAt(float t, const BoardFeet& f, float w[2], float* trust = nullptr) const;   // trust: BoardFeet::trust
    bool pelPending_ = false;
    float pel_[3] = {0, 0, 0};
    bool rotPending_ = false;             // a back pull not keyed yet turned the pelvis: DiscardPending gives it back
    std::vector<PosKey> rotBefore_;
    std::vector<PosKey> ikPelRot_;       // 2026-12-06: the pelvis rotation keys when a back gesture began
    std::vector<FTr> ikBody_;             // P6 lot 2: whole pose at the start of an arm gesture (spine follow)
    float ikSwivel_ = 0.f;                // 2026-12-08 (review): the knee / elbow turn of the gesture, unwrapped (IkMoveJoint)
    bool ikSwivelSet_ = false;
    std::map<int, Quat> ikPendBase_;      // P6 lot 2: pending changes at the start of that gesture
    float simRatio_ = 0.5f;
    int ikBaseHand_ = -1;                 // running IK gesture
    FTr ikBase_[4] = {};                  // arm parent, arm, forearm, hand: pose at the start of the gesture
    IkJoint ikKind_ = IkJoint::None;      // handle of the current gesture
    FTr ikBaseRoot_[2] = {};              // clavicle parent, clavicle: pose at the start of a shoulder gesture
    std::vector<Snap> undo_, redo_;
    // clipboard (copy / paste)
    enum ClipKind { CB_None, CB_Pose, CB_Keys };
    ClipKind clipKind_ = CB_None;
    std::map<int, Quat> cbPose_;          // pose: key value of each bone
    bool cbHasPel_ = false;               // pose: pelvis offset copied
    float cbPel_[3] = {0, 0, 0};
    struct CbKey { float dt; std::vector<std::pair<int, Key>> bones; bool hasPel = false; PosKey pel{}; std::vector<std::pair<int, PosKey>> lists; };
    static constexpr int kCbLists = 7;
    std::vector<PosKey>& CbList(int id) { return id == 0 ? clip_.pelvisRot : id <= 2 ? clip_.feetA[id - 1] : id <= 4 ? clip_.feetB[id - 3] : clip_.feetC[id - 5]; }
    bool cbHasRot_ = false, cbHasFoot_[2] = {false, false};   // pose copy: pelvis turn, board feet of a side
    float cbRot_[3] = {0, 0, 0};
    BoardFeet cbFeet_;
    std::vector<CbKey> cbKeys_;           // keys: one entry per copied (row, time), dt from the first one
    // locked ends
    bool startLinked_ = false;            // a landing whose start is its trick's end (LinkStartToTrick)
    // 2026-12-10: the trick's seat weights at its end (the player keeps them from one layer to the next): a linked
    // landing's preview starts from them, not from its own gap's (-1: none)
    float linkSeatW_[2] = {-1.f, -1.f};
    float linkTrust_ = -1.f;   // 2026-12-11: and the deck's trust there (the player's trustW_ goes on across the layers)
    bool landCover_ = false;              // the trick has a landing clip for all its variants (given by the app)
    void LockKeysAt(float t, bool skipLegs);
    bool EndLockedRule() const;           // the end lock rule alone (without the "trick end still posed" exception)
    void ApplyEndLockFrom(bool endLockedBefore);   // the end is locked if it was before the change, or is now
    struct LockGuard {
        EditorDoc& d; bool end;
        explicit LockGuard(EditorDoc& x) : d(x), end(x.EndLocked()) {}
        ~LockGuard() { d.ApplyEndLockFrom(end); }
    };
};
// 2026-11-26: a bool extra root field of a clip ("lockEnds"): set or replaced, read (missing = def)
void SetClipExtraBool(Clip& c, const char* name, bool v);
bool ClipExtraBool(const Clip& c, const char* name, bool def);
