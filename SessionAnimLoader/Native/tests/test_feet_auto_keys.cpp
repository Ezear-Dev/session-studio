// 2026-12-11 (owner): a foot's automatic keys in a trick are Smooth, none sits at the landing marker (the last one is at
// the trick's last instant, the junction with its landing clip); a stretch where the foot only stays put is Linear (the
// spline swung it 0.5 to 0.9 cm the wrong way). The linked landing keeps carrying the trick's end. Synthetic figure: runs
// without the owner's files
#include "check.h"
#include "../src/clip.h"
#include "../src/figure.h"
#include "../src/mirror.h"
#include "../src/skeleton.h"
#include "../../../SessionStudio/model/editor_doc.h"
#include <algorithm>
#include <cmath>

namespace {
std::string Skel() {
    SkeletonFile s; s.names = RefNames(); s.parents = RefParents(); s.refPos = RefPositions(); s.conv = RefMirror().conv;
    return SkeletonToJson(s);
}
// 0.8 s in the air (flip from frame 6, landing from frame 18), then 0.8 s on the ground
FigureRec Fig() {
    FigureRec f; f.figure = "KickFlip_RGS_regular"; f.bones = (int)RefNames().size();
    for (int i = 0; i < 48; i++) {
        f.times.push_back(i / 30.f); f.ratios.push_back(0.f);
        f.phases.push_back(i >= 24 ? FigureRecorder::kGroundPhase : i < 1 ? 0 : i < 6 ? 1 : i < 14 ? 2 : i < 18 ? 3 : 4);
        for (int b = 0; b < f.bones; b++) {   // knees bent, so a foot can be moved
            const bool calf = RefNames()[b] == "AMXX_L_Calf" || RefNames()[b] == "AMXX_R_Calf";
            f.frames.push_back(calf ? QFromRotatorDeg(0.f, 40.f, 0.f) : QIdent);
        }
    }
    return f;
}
const FigureVariant kTrick{ST_Trick, "KickFlip", STANCE_Normal, false};
const FigureVariant kLand{ST_Landing, "KickFlip", STANCE_Normal, false};

bool Trick(EditorDoc& d) {
    std::string err;
    if (!d.LoadSkeleton(Skel(), err) || !d.LoadFigure(FigureToJson(Fig()), kTrick, err)) return false;
    d.NewClip(kTrick);
    d.footCollide = false;
    return true;
}
bool Landing(EditorDoc& d) {
    std::string err;
    FigureRec tail;
    if (!d.LoadSkeleton(Skel(), err) || !GroundTailFigure(Fig(), tail)) return false;
    tail.figure = "Landing_KickFlip_RGS_regular";
    if (!d.LoadFigure(FigureToJson(tail), kLand, err)) return false;
    d.NewClip(kLand);
    d.footCollide = false;
    return true;
}
float End(const EditorDoc& d) {
    const TrickMarkers m = d.Markers();
    return m.ok && m.ground > 0.f ? std::min(m.ground, d.clip().duration) : d.clip().duration;
}
// moves the right foot 8 cm sideways and 10 cm up at t
bool Move(EditorDoc& d, float t) {
    const auto names = RefNames();
    int foot = -1;
    for (int i = 0; i < (int)names.size(); i++) if (names[i] == "AMXX_R_Foot") foot = i;
    if (foot < 0) return false;
    std::vector<FTr> cs;
    d.ComponentPose(t, cs, false);
    const float target[3] = {cs[foot].px, cs[foot].py + 8.f, cs[foot].pz + 10.f};
    return d.BoardFootTo(1, target, t);
}
const PosKey* At(const std::vector<PosKey>& keys, float t) {
    for (const PosKey& k : keys) if (std::fabs(k.t - t) < 2e-3f) return &k;
    return nullptr;
}
// how far knee, slide, turn, lift, roll go on the other side of 0 or past the moved key's value
float WrongWay(const EditorDoc& d, float movedAt) {
    const BoardFeet key = d.FeetAt(movedAt);
    float out = 0.f;
    for (float x = 0.f; x <= d.clip().duration; x += 0.002f) {
        const BoardFeet f = d.FeetAt(x);
        const float v[3] = {f.knee[1], f.slide[1][0], f.slide[1][1]}, k[3] = {key.knee[1], key.slide[1][0], key.slide[1][1]};
        for (int i = 0; i < 3; i++) out = std::max(out, std::max(std::min(0.f, k[i]) - v[i], v[i] - std::max(0.f, k[i])));
    }
    return out;
}
} // namespace

TEST(feet_auto_keys_mid_flip) {
    EditorDoc d;
    if (!Trick(d)) { CHECK(false); return; }
    const float flip = d.PhaseStart(2), land = d.PhaseStart(4), end = End(d);
    CHECK(flip > 0.1f && land > flip + 0.1f && end > land + 0.1f);
    const float mid = d.KeyTime(0.5f * (flip + land));
    CHECK(Move(d, mid));
    const auto& A = d.clip().feetA[1];
    const auto& B = d.clip().feetB[1];
    const auto& C = d.clip().feetC[1];
    CHECK(A.size() == 4 && B.size() == 4 && C.size() == 4);
    CHECK(At(A, 0.f) && At(A, flip) && At(A, mid) && At(A, end));
    CHECK(!At(A, land));   // nothing holds the legs at the landing marker
    if (A.size() != 4 || B.size() != 4 || C.size() != 4) return;
    for (int i = 0; i < 4; i++) {
        CHECK(!A[i].step && !B[i].step);
        CHECK(!C[i].smooth && !C[i].step);          // attached / free (and the rise): as before, never a spline
        CHECK(std::fabs(C[i].v[0] - 1.f) < 1e-6f);
    }
    CHECK(!A[0].smooth && !B[0].smooth);            // still stretch start -> flip
    for (int i = 1; i < 4; i++) CHECK(A[i].smooth && B[i].smooth);
    const BoardFeet moved = d.FeetAt(mid);
    CHECK(std::fabs(moved.slide[1][0]) + std::fabs(moved.slide[1][1]) + std::fabs(moved.rise[1]) > 4.f);
    CHECK(WrongWay(d, mid) < 0.05f);
    const BoardFeet last = d.FeetAt(end);           // the last instant keeps the base values
    CHECK(std::fabs(last.slide[1][0]) < 1e-4f && std::fabs(last.slide[1][1]) < 1e-4f && std::fabs(last.rise[1]) < 1e-4f && std::fabs(last.knee[1]) < 1e-4f);
    // a second move and a re-drag keep what each key has
    CHECK(Move(d, mid));
    CHECK(!d.clip().feetA[1][0].smooth && d.clip().feetA[1][1].smooth && d.clip().feetA[1][2].smooth);
}

TEST(feet_auto_keys_before_the_flip) {
    EditorDoc d;
    if (!Trick(d)) { CHECK(false); return; }
    const float flip = d.PhaseStart(2), end = End(d);
    const float early = d.KeyTime(0.5f * flip);
    CHECK(early > 0.03f && Move(d, early));
    const auto& A = d.clip().feetA[1];
    CHECK(A.size() == 4);
    if (A.size() != 4) return;
    CHECK(At(A, flip) && At(A, end));
    CHECK(A[0].smooth && A[1].smooth && !A[2].smooth && A[3].smooth);   // flip -> end is the still stretch here
    CHECK(WrongWay(d, early) < 0.05f);
}

TEST(feet_auto_keys_existing_keys_unchanged) {
    EditorDoc d;
    if (!Trick(d)) { CHECK(false); return; }
    const float flip = d.PhaseStart(2), land = d.PhaseStart(4);
    const float mid = d.KeyTime(0.5f * (flip + land));
    CHECK(Move(d, mid));
    Clip& c = d.clip();   // as an older clip: every key Linear
    for (auto* list : {&c.feetA[1], &c.feetB[1]}) for (PosKey& k : *list) k.smooth = false;
    const size_t before = c.feetA[1].size();
    const float later = d.KeyTime(0.5f * (mid + End(d)));
    CHECK(Move(d, later));
    CHECK(d.clip().feetA[1].size() == before + 1);
    for (const PosKey& k : d.clip().feetA[1]) CHECK(k.smooth == (std::fabs(k.t - later) < 2e-3f));
}

TEST(feet_auto_keys_none_at_the_landing_clips_end) {
    EditorDoc l;
    if (!Landing(l)) { CHECK(false); return; }
    const float t = l.KeyTime(0.3f);
    CHECK(Move(l, t));
    const auto& A = l.clip().feetA[1];
    CHECK(A.size() == 2 && At(A, 0.f) && At(A, t) && !At(A, l.clip().duration));
    if (A.size() == 2) CHECK(A[0].smooth && A[1].smooth);
}

TEST(feet_auto_keys_junction_locked_and_unlocked) {
    EditorDoc d, l;
    if (!Trick(d) || !Landing(l)) { CHECK(false); return; }
    CHECK(d.LockEnds() && d.clip().legsAfterCatch);   // a new trick clip
    const float flip = d.PhaseStart(2), land = d.PhaseStart(4), end = d.clip().duration;
    CHECK(std::fabs(End(d) - end) < 1e-3f);
    CHECK(Move(d, d.KeyTime(0.5f * (flip + land))));
    // Lock the landing (no landing clip of its own): the last instant is locked, and still at the base values
    CHECK(d.LockedAt(end));
    CHECK(std::fabs(d.FeetAt(end).slide[1][0]) + std::fabs(d.FeetAt(end).slide[1][1]) < 1e-3f);
    // unlocked: the last instant can be posed, and the landing starts from it
    d.SetHasLandingCover(true);
    CHECK(!d.LockedAt(end));
    CHECK(Move(d, end));
    const BoardFeet te = d.FeetAt(end);
    CHECK(std::fabs(te.slide[1][0]) + std::fabs(te.slide[1][1]) + std::fabs(te.rise[1]) > 4.f);
    CHECK(l.LinkStartToTrick(d));
    const BoardFeet start = l.FeetAt(0.f);
    CHECK(std::fabs(start.slide[1][0] - te.slide[1][0]) < 0.05f && std::fabs(start.slide[1][1] - te.slide[1][1]) < 0.05f && std::fabs(start.rise[1] - te.rise[1]) < 0.05f);
}

// 2026-12-11 (owner): the same for the torso and the arms: start, flip, last instant; none at the landing marker
TEST(body_auto_keys_none_at_the_landing_marker) {
    EditorDoc d;
    if (!Trick(d)) { CHECK(false); return; }
    const float flip = d.PhaseStart(2), land = d.PhaseStart(4), end = End(d);
    CHECK(d.SeedKeys() > 0);
    CHECK(!d.clip().tracks.empty());
    for (const Track& tr : d.clip().tracks) {
        CHECK(tr.keys.size() == 3);
        if (tr.keys.size() != 3) return;
        CHECK(std::fabs(tr.keys[0].t) < 1e-3f && std::fabs(tr.keys[1].t - flip) < 1e-3f && std::fabs(tr.keys[2].t - end) < 1e-3f);
        CHECK(std::fabs(tr.keys[1].t - land) > 0.05f);
        for (const Key& k : tr.keys) CHECK(k.smooth);
    }
    EditorDoc l;   // and its untouched landing clip gets no body key from it
    if (!Landing(l)) { CHECK(false); return; }
    l.SeedLandingFromTrick(d.clip(), false);
    CHECK(l.clip().tracks.empty());
}
