// Session Studio -- EditorDoc: hand IK and per-bone timeline rows.
#include "editor_doc.h"
#include "ik.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kKeyEps = 1e-3f;
bool IsHandGroup(const std::string& n) { return n.find("_Hand") != std::string::npos || n.find("Finger") != std::string::npos; }
int Side(const std::string& n) { return n.find("_L_") != std::string::npos ? 0 : n.find("_R_") != std::string::npos ? 1 : -1; }
std::string Short(const std::string& n) { return n.rfind("AMXX_", 0) == 0 ? n.substr(5) : n; }
} // namespace

// ------------------------------------------------------------------ v0.32 feet on the board
int EditorDoc::LegSide(int bone) const {
    if (!rig_.Ok() || bone < 0 || bone >= BoneCount()) return -1;
    for (int s = 0; s < 2; s++)
        if (bone == rig_.thigh[s] || bone == rig_.calf[s] || ((int)rig_.footSide.size() > bone && rig_.footSide[bone] == s)) return s;
    return -1;
}

namespace {
float Tenth(float v) { return std::round(v * 10.f) / 10.f; }
constexpr float kAttachCm = 3.5f;   // a free foot whose ankle would move less than this to lie on the deck attaches
constexpr float kAttachEdge = 4.f, kDetachEdge = 6.f;   // cm past the deck's outline (as the ankle is held to it)
constexpr float kDetachUp = 5.f;    // cm above the highest heel lift: the foot comes off
// the point in the deck's frame: how far past the outline (<= 0: over the deck)
float PastDeck(const BoardPose& deck, const float p[3]) {
    float v[3] = {p[0] - deck.p[0], p[1] - deck.p[1], p[2] - deck.p[2]};
    QRotVec(QInv(deck.q), v[0], v[1], v[2]);
    return std::max(std::fabs(v[0]) - kDeckFootHalfLength, std::fabs(v[1]) - kDeckFootHalfWidth);
}
}

// a held clip keeps one value for all the time; else the side's settings are keyed at t
void EditorDoc::StoreFeet(int side, float t, const BoardFeet& f, bool startFree) {
    BoardFeet& c = clip_.boardFeet;
    if (IsHold()) {
        c.knee[side] = f.knee[side]; c.turn[side] = f.turn[side]; c.lift[side] = f.lift[side];
        c.slide[side][0] = f.slide[side][0]; c.slide[side][1] = f.slide[side][1];
        c.roll[side] = f.roll[side];
        c.rise[side] = f.rise[side];
        c.placed[side] = f.placed[side] && f.on[side] >= 0.5f;
        return;
    }
    if (!std::isfinite(t)) t = 0.f;
    t = KeyTime(std::clamp(t, 0.f, clip_.duration));
    auto put = [&](float at, const BoardFeet& v) {
        auto one = [&](std::vector<PosKey>& keys, float x, float y, float z, bool smooth = true) {
            for (auto& k : keys) if (std::fabs(k.t - at) < kKeyEps) { k.v[0] = x; k.v[1] = y; k.v[2] = z; return; }
            keys.push_back(PosKey{at, {x, y, z}, smooth});
            std::sort(keys.begin(), keys.end(), [](const PosKey& a, const PosKey& b) { return a.t < b.t; });
        };
        one(clip_.feetA[side], v.knee[side], v.slide[side][0], v.slide[side][1]);
        one(clip_.feetB[side], v.turn[side], v.lift[side], v.roll[side]);
        one(clip_.feetC[side], v.on[side] >= 0.5f ? 1.f : 0.f, v.rise[side], 0.f, false);
    };
    // the first key in the middle: the start keeps what it had (as for the bones)
    if (clip_.feetA[side].empty() && autoStartKey && t > kKeyEps) {
        BoardFeet start = c;
        if (startFree) start.on[side] = 0.f;   // else the foot posed at the start would be snapped to the deck
        put(0.f, start);
    }
    put(t, f);
    c.knee[side] = c.turn[side] = c.lift[side] = c.roll[side] = c.rise[side] = c.slide[side][0] = c.slide[side][1] = 0.f;   // the keys replace them
    c.placed[side] = false;
}

void EditorDoc::ResetFeet() {
    Checkpoint("feet on the board");
    const bool snap = clip_.boardFeet.snap;
    clip_.boardFeet = BoardFeet{};
    clip_.boardFeet.snap = snap;
    for (int s = 0; s < 2; s++) { clip_.feetA[s].clear(); clip_.feetB[s].clear(); clip_.feetC[s].clear(); }
    clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(), [](const Track& tr) { return IsLegBone(tr.bone); }), clip_.tracks.end());
    for (auto it = pending_.begin(); it != pending_.end();) it = IsLegBone(skel_.names[it->first]) ? pending_.erase(it) : std::next(it);
}

bool EditorDoc::BoardKneeToward(int side, const float target[3], float t) {
    if (!BoardFeetOn() || side < 0 || side > 1) return false;
    BoardFeet w = FeetAt(t);
    BoardFeet base = w;
    base.knee[side] = 0.f;
    std::vector<FTr> cs;
    feetOverride_ = &base;
    ComponentPose(t, cs, false);
    feetOverride_ = nullptr;
    const float k = KneeOutToward(cs.data(), rig_, side, target);
    if (!std::isfinite(k)) return false;
    w.knee[side] = std::round(k);
    StoreFeet(side, t, w);
    return true;
}

bool EditorDoc::BoardKneeSet(int side, float deg, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || !std::isfinite(deg)) return false;
    BoardFeet w = FeetAt(t);
    w.knee[side] = std::round(std::clamp(deg, -kKneeOutMax, kKneeOutMax));
    StoreFeet(side, t, w);
    return true;
}

bool EditorDoc::BoardFootTo(int side, const float target[3], float t) {
    if (!BoardFeetOn() || side < 0 || side > 1) return false;
    BoardPose edge;
    if (BoardAt(t, edge)) {   // dragged clearly off the deck (further out than the foot already is): it comes off
        std::vector<FTr> now;
        ComponentPose(t, now, false);
        const float at[3] = {now[rig_.foot[side]].px, now[rig_.foot[side]].py, now[rig_.foot[side]].pz};
        if (PastDeck(edge, target) > std::max(0.f, PastDeck(edge, at)) + kDetachEdge && LegKeysFree()) { Detach(side, t); return true; }
    }
    BoardPose deck;   // review 2026-12-07: without the deck's up, the knee's circle is unknown: a plain slide
    if (!lockKnee || !DeckFor(t, deck)) return BoardSlideTo(side, target, t);
    if (!lockSet_[side]) BoardKneeLockBegin(side, t);
    return SeatLockedKnee(side, target, t);
}

void EditorDoc::BoardKneeLockBegin(int side, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1) return;
    std::vector<FTr> cs;
    ComponentPose(t, cs, false);
    const FTr& K = cs[rig_.calf[side]];
    lockKnee_[side][0] = K.px; lockKnee_[side][1] = K.py; lockKnee_[side][2] = K.pz;
    lockSet_[side] = true;
}

// A foot on the board with its knee kept: the ankle can only be where it is one shin from the knee AND at its height on
// the deck, a circle. The foot goes to the point of that circle nearest the one asked, then the knee is turned back.
bool EditorDoc::SeatLockedKnee(int side, const float want[3], float t) {
    const int ca = rig_.calf[side], ft = rig_.foot[side];
    const float* K = lockKnee_[side];
    BoardPose deck;
    float up[3] = {0.f, 0.f, 1.f};
    if (DeckFor(t, deck)) QRotVec(deck.q, up[0], up[1], up[2]);
    float goal[3] = {want[0], want[1], want[2]};
    for (int it = 0; it < 4; it++) {   // the height over the deck changes a little with the place (the kicks): again
        std::vector<FTr> now;
        ComponentPose(t, now, false);
        const float* A = &now[ft].px;
        float shin = 0.f, h = 0.f;
        for (int k = 0; k < 3; k++) { const float d = A[k] - (&now[ca].px)[k]; shin += d * d; h += (A[k] - K[k]) * up[k]; }
        float flat[3], along = 0.f, l = 0.f;
        for (int k = 0; k < 3; k++) along += (want[k] - K[k]) * up[k];
        for (int k = 0; k < 3; k++) { flat[k] = want[k] - K[k] - along * up[k]; l += flat[k] * flat[k]; }
        l = std::sqrt(l);
        if (l < 1e-3f) break;
        const float radius = std::sqrt(std::max(0.f, shin - h * h));
        for (int k = 0; k < 3; k++) goal[k] = K[k] + h * up[k] + flat[k] * radius / l;
        BoardSlideTo(side, goal, t);
        BoardKneeToward(side, K, t);
    }
    std::vector<FTr> done;
    ComponentPose(t, done, false);
    float off = 0.f, miss = 0.f, along = 0.f;
    for (int k = 0; k < 3; k++) along += (want[k] - (&done[ft].px)[k]) * up[k];
    for (int k = 0; k < 3; k++) {
        const float dk = (&done[ca].px)[k] - K[k], df = want[k] - (&done[ft].px)[k] - along * up[k];
        off += dk * dk;
        miss += df * df;
    }
    if (off > 1.f || miss > 1.f) kneeLimited_ = true;
    // review 2026-12-07: false (the caller says "not possible here") only when the knee itself could not be kept; a foot
    // stopped short of the point asked is the lock working, said by kneeLimited_ (off, miss: squared cm)
    return off <= 1.5f * 1.5f;
}

bool EditorDoc::BoardSlideTo(int side, const float target[3], float t) {
    BoardFeet w = FeetAt(t);
    BoardFeet base = w;
    base.slide[side][0] = base.slide[side][1] = 0.f;
    base.turn[side] = 0.f;
    std::vector<FTr> cs;
    feetOverride_ = &base;
    ComponentPose(t, cs, false);
    feetOverride_ = nullptr;
    float sl[2];
    BoardPose deck;
    const BoardPose* dk = DeckFor(t, deck) ? &deck : nullptr;
    // 2026-12-10 (owner: in a kickflip the back foot could hardly be dragged across, "as if the board were shifted"): a
    // foot that is not seated (a trick before its landing, a foot the game lifts) slides along its own axes, as the
    // player places it (the free pass has no deck); solved on the deck's plane instead, one direction was nearly out of
    // reach on a board leaned 20-35 deg (-4.6 .. -2.0 cm across). Solved the player's way now
    if (dk && w.autoSeat) {
        BoardFeet probe = w;
        if (!probe.Side(side)) probe.slide[side][0] = 1e-3f;   // an untouched foot: its weight as it will be once moved
        float sw[2] = {-1.f, -1.f};
        SeatWeightsAt(t, probe, sw);
        if (sw[side] >= 0.f && sw[side] < 0.5f) dk = nullptr;
    }
    // 2026-12-10 (same report, the back foot tucked up in the air with its leg bent at 42 % stopped across the deck): a
    // free foot slides in its sole's own plane, so it could not go where its sole faces. Its slide and its rise (along
    // the deck's up, as the player raises it) are solved together: the foot goes where it is pulled, as far as the leg
    // reaches
    if (!dk && w.autoSeat && rig_.Ok()) {
        BoardFeet flat = base;
        flat.rise[side] = 0.f;
        std::vector<FTr> c0;
        feetOverride_ = &flat;
        ComponentPose(t, c0, false);
        feetOverride_ = nullptr;
        const FTr& F = c0[rig_.foot[side]];
        float a[3] = {0.f, 1.f, 0.f}, b[3] = {0.f, 0.f, 1.f}, u[3] = {0.f, 0.f, 1.f};
        QRotVec(TrQ(F), a[0], a[1], a[2]);
        QRotVec(TrQ(F), b[0], b[1], b[2]);
        if (DeckFor(t, deck)) QRotVec(deck.q, u[0], u[1], u[2]);
        const float v[3] = {target[0] - F.px, target[1] - F.py, target[2] - F.pz};
        // v = a s0 + b s1 + u r (Cramer)
        auto det3 = [](const float x[3], const float y[3], const float z[3]) {
            return x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0]) + x[2] * (y[0] * z[1] - y[1] * z[0]);
        };
        const float D = det3(a, b, u);
        if (std::fabs(D) > 0.2f) {   // the deck's up well off the sole's plane
            const float s0 = det3(v, b, u) / D, s1 = det3(a, v, u) / D, r = det3(a, b, v) / D;
            w.slide[side][0] = Tenth(std::clamp(s0, -kFootSlideMax, kFootSlideMax));
            w.slide[side][1] = Tenth(std::clamp(s1, -kFootSlideMax, kFootSlideMax));
            w.rise[side] = Tenth(std::clamp(r, kFootRiseMin, kFootRiseMax));
            StoreFeet(side, t, w);
            return true;
        }
    }
    FootSlideToward(cs.data(), rig_, side, target, sl, dk);
    // 2026-12-05: the snap lays the sole on the deck's surface (a roll about the middle of the sole), which moves the
    // ankle off the plain slide when the game's sole is tilted against the deck: the slide is corrected on the ankle as
    // it really lands (up to 3 passes, each kept only if it gets nearer), so the foot follows the gizmo without creeping
    if (dk) {
        const int fb = rig_.foot[side];
        auto miss = [&](const float s2[2], float e[3]) {
            BoardFeet trial = w;
            trial.slide[side][0] = s2[0];
            trial.slide[side][1] = s2[1];
            std::vector<FTr> now;
            feetOverride_ = &trial;
            ComponentPose(t, now, false);
            feetOverride_ = nullptr;
            if ((int)now.size() <= fb) { e[0] = e[1] = e[2] = 0.f; return 0.f; }
            for (int k = 0; k < 3; k++) e[k] = target[k] - (&now[fb].px)[k];
            float up[3] = {0.f, 0.f, 1.f};   // in the deck's plane: the height is the snap's, not the slide's
            QRotVec(dk->q, up[0], up[1], up[2]);
            const float eu = e[0] * up[0] + e[1] * up[1] + e[2] * up[2];
            for (int k = 0; k < 3; k++) e[k] -= eu * up[k];
            return std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        };
        float e[3];
        float err = miss(sl, e);
        for (int it = 0; it < 3 && err > 0.05f; it++) {
            const float aim[3] = {cs[fb].px + e[0], cs[fb].py + e[1], cs[fb].pz + e[2]};
            float d[2], s2[2], e2[3];
            FootSlideToward(cs.data(), rig_, side, aim, d, dk);
            for (int k = 0; k < 2; k++) s2[k] = std::clamp(sl[k] + d[k], -kFootSlideMax, kFootSlideMax);
            const float err2 = miss(s2, e2);
            if (err2 >= err - 1e-3f) break;
            sl[0] = s2[0]; sl[1] = s2[1]; err = err2;
            for (int k = 0; k < 3; k++) e[k] = e2[k];
        }
        // 2026-12-10 (owner: since the tricks follow the game's feet the foot LEAPS as soon as it is dragged; Ollie at the pop):
        // with the board leaned against a level foot one slide axis barely moves the foot along the deck, so 3 cm of drag
        // asked 28 cm of slide and the foot went 15 cm. A solution that moves the foot much more than the drag asked is
        // dropped for one linearised round the current slide, leaving out the direction the slides can hardly produce
        auto ankleAt = [&](const float s2[2], float a[3]) {
            BoardFeet trial = w;
            trial.slide[side][0] = s2[0];
            trial.slide[side][1] = s2[1];
            std::vector<FTr> now;
            feetOverride_ = &trial;
            ComponentPose(t, now, false);
            feetOverride_ = nullptr;
            if ((int)now.size() <= fb) { a[0] = a[1] = a[2] = 0.f; return false; }
            for (int k = 0; k < 3; k++) a[k] = (&now[fb].px)[k];
            return true;
        };
        float at0[3], at1[3];
        if (ankleAt(w.slide[side], at0) && ankleAt(sl, at1)) {
            auto dist = [](const float p[3], const float q[3]) { return std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2])); };
            if (dist(at1, at0) > 2.f * dist(target, at0) + 1.f) {
                std::vector<FTr> csNow;
                feetOverride_ = &w;
                ComponentPose(t, csNow, false);
                feetOverride_ = nullptr;
                float d[2];
                FootSlideToward(csNow.data(), rig_, side, target, d, dk, 0.1f);
                for (int k = 0; k < 2; k++) sl[k] = std::clamp(w.slide[side][k] + d[k], -kFootSlideMax, kFootSlideMax);
            }
        }
    }
    w.slide[side][0] = Tenth(sl[0]);
    w.slide[side][1] = Tenth(sl[1]);
    StoreFeet(side, t, w);
    return true;
}

bool EditorDoc::BoardFootTurnTo(int side, Quat footComp, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1) return false;
    BoardFeet w = FeetAt(t);
    BoardFeet base = w;   // 2026-12-05: the rings turn the foot flat (its X) and lift heel / toes (its Z)
    base.turn[side] = 0.f;
    base.lift[side] = 0.f;
    std::vector<FTr> cs;
    feetOverride_ = &base;
    ComponentPose(t, cs, false);
    feetOverride_ = nullptr;
    BoardPose deck;
    float turn, lift;
    FootTurnLiftOf(cs.data(), rig_, side, footComp, DeckFor(t, deck) ? &deck : nullptr, turn, lift);
    w.turn[side] = std::round(turn);
    w.lift[side] = std::round(lift);
    StoreFeet(side, t, w);
    return true;
}

bool EditorDoc::BoardFootTurnAxis(int side, float t, float axis[3]) const {
    if (!BoardFeetOn() || side < 0 || side > 1) return false;
    std::vector<FTr> cs;
    ComponentPose(t, cs, false);
    BoardPose deck;
    FootTurnAxis(cs.data(), rig_, side, DeckFor(t, deck) ? &deck : nullptr, axis);
    return true;
}

void EditorDoc::BoardFootTurnBy(int side, float deg, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || !std::isfinite(deg)) return;
    BoardFeet w = FeetAt(t);
    w.turn[side] = std::clamp(w.turn[side] + deg, -kFootTurnMax, kFootTurnMax);
    StoreFeet(side, t, w);
}

bool EditorDoc::BoardFootLiftTo(int side, const float target[3], float t) {
    if (!BoardFeetOn() || side < 0 || side > 1) return false;
    BoardFeet w = FeetAt(t);
    BoardFeet base = w;   // the pose without this lift: the height is measured from its ankle
    base.lift[side] = 0.f;
    std::vector<FTr> cs;
    feetOverride_ = &base;
    ComponentPose(t, cs, false);
    feetOverride_ = nullptr;
    BoardPose deck;
    const BoardPose* dk = DeckFor(t, deck) ? &deck : nullptr;
    float up[3];
    FootLiftUp(cs.data(), rig_, side, dk, up);
    const FTr& A = cs[rig_.foot[side]];
    const float d = (target[0] - A.px) * up[0] + (target[1] - A.py) * up[1] + (target[2] - A.pz) * up[2];
    float lift;
    if (d <= 0.f) lift = std::max(-kTipLiftMax, d * 3.f);   // down: the toes rise (the ankle stays, so 3 deg per cm)
    else {   // up: the heel lift whose ankle reaches that height (the rise grows with the angle)
        auto rise = [&](float deg) {
            std::vector<FTr> p = cs;
            BoardFeet one;
            one.lift[side] = deg;
            ApplyBoardFeet(p.data(), (int)p.size(), rig_, one, dk);
            const FTr& B = p[rig_.foot[side]];
            return (B.px - A.px) * up[0] + (B.py - A.py) * up[1] + (B.pz - A.pz) * up[2];
        };
        float lo = 0.f, hi = kHeelLiftMax;
        if (d > rise(hi) + kDetachUp && LegKeysFree()) { Detach(side, t); return true; }
        if (rise(hi) <= d) lift = hi;
        else {
            for (int i = 0; i < 16; i++) { const float mid = 0.5f * (lo + hi); (rise(mid) < d ? lo : hi) = mid; }
            lift = 0.5f * (lo + hi);
        }
    }
    BoardPose lockDeck;   // review 2026-12-07: the knee's circle needs the deck's up
    const bool lock = lockKnee && DeckFor(t, lockDeck);
    if (lock && !lockSet_[side]) BoardKneeLockBegin(side, t);
    w.lift[side] = std::round(lift);
    StoreFeet(side, t, w);
    if (lock) {   // the heel went up or down: the foot slides to stay one shin from its knee
        std::vector<FTr> now;
        ComponentPose(t, now, false);
        const FTr& A2 = now[rig_.foot[side]];
        const float at[3] = {A2.px, A2.py, A2.pz};
        SeatLockedKnee(side, at, t);
    }
    return true;
}

// ------------------------------------------------------------------ IK
bool EditorDoc::IkChain(int bone, int& upper, int& fore, int& hand) const {
    if (bone < 0 || bone >= BoneCount()) return false;
    const std::string& n = skel_.names[bone];
    const bool arm = n.find("UpperArm") != std::string::npos || n.find("Forearm") != std::string::npos || IsHandGroup(n);
    const bool leg = IsLegBone(n);   // P5b : Thigh, Calf, Foot, Toe
    if (!arm && !leg) return false;
    const size_t p = n.find(Side(n) == 0 ? "_L_" : "_R_");
    if (Side(n) < 0 || p == std::string::npos) return false;
    const std::string prefix = n.substr(0, p + 3);   // "AMXX_L_"
    const char* parts[3] = {"UpperArm", "Forearm", "Hand"};
    if (leg) { parts[0] = "Thigh"; parts[1] = "Calf"; parts[2] = "Foot"; }
    upper = fore = hand = -1;
    for (int i = 0; i < BoneCount(); i++) {
        if (skel_.names[i] == prefix + parts[0]) upper = i;
        else if (skel_.names[i] == prefix + parts[1]) fore = i;
        else if (skel_.names[i] == prefix + parts[2]) hand = i;
    }
    if (leg && !IsEditable(hand)) return false;   // legs: only in a trick clip
    return upper >= 0 && fore >= 0 && hand >= 0 && skel_.parents[fore] == upper && skel_.parents[hand] == fore;
}

bool EditorDoc::SpineChain(int bone, std::vector<int>& chain, std::vector<float>& maxDeg, int& end) const {
    chain.clear();
    maxDeg.clear();
    end = -1;
    if (bone < 0 || bone >= BoneCount()) return false;
    const std::string& n = skel_.names[bone];
    const bool back = n.find("_Spine") != std::string::npos, head = n.find("_Neck") != std::string::npos || n.find("_Head") != std::string::npos;
    if (!back && !head) return false;
    int neck = -1, top = -1, s[3] = {-1, -1, -1};
    for (int i = 0; i < BoneCount(); i++) {
        if (skel_.names[i] == "AMXX_Neck") neck = i;
        else if (skel_.names[i] == "AMXX_Head") top = i;
        else for (int k = 0; k < 3; k++) if (skel_.names[i] == "AMXX_Spine" + std::to_string(k + 1)) s[k] = i;
    }
    if (back) {
        // 2026-12-06 (owner: pulling the mid back must act on the lower back and the pelvis): the pelvis and the spine
        // bones up to the picked one; the joint pulled is the next one up
        int picked = -1;
        for (int k = 0; k < 3; k++) if (s[k] == bone) picked = k;
        if (picked < 0) return false;
        if (PelvisBone() >= 0) { chain.push_back(PelvisBone()); maxDeg.push_back(30.f); }
        for (int k = 0; k <= picked; k++) if (s[k] >= 0 && IsEditable(s[k])) { chain.push_back(s[k]); maxDeg.push_back(30.f); }
        end = picked < 2 ? s[picked + 1] : neck;
    } else if (neck >= 0 && top >= 0 && IsEditable(neck) && IsEditable(top)) {
        chain = {neck, top};   // the head bone carries the bend on (it does not move its own joint)
        maxDeg = {45.f, 30.f};
        end = top;
    }
    return !chain.empty() && end >= 0;
}

IkJoint EditorDoc::IkHandle(int bone, int& root, int& upper, int& fore, int& end) const {
    root = upper = fore = end = -1;
    if (bone < 0 || bone >= BoneCount()) return IkJoint::None;
    const std::string& n = skel_.names[bone];
    {
        std::vector<int> chain;
        std::vector<float> maxDeg;
        int joint;
        if (SpineChain(bone, chain, maxDeg, joint)) { end = joint; return IkJoint::Spine; }
    }
    int chainBone = bone;
    const bool clav = n.find("Clavicle") != std::string::npos;
    if (clav) {   // clavicle: the arm chain on its side (its UpperArm child)
        chainBone = -1;
        for (int i = 0; i < BoneCount(); i++)
            if (skel_.parents[i] == bone && skel_.names[i].find("UpperArm") != std::string::npos) chainBone = i;
        if (chainBone < 0) return IkJoint::None;
    }
    if (!IkChain(chainBone, upper, fore, end) || !IsEditable(upper) || !IsEditable(fore) || !IsEditable(end)) {
        upper = fore = end = -1;
        return IkJoint::None;
    }
    const std::string& cn = skel_.names[chainBone];
    if (clav || cn.find("UpperArm") != std::string::npos) {
        root = skel_.parents[upper];
        if (root < 0 || skel_.names[root].find("Clavicle") == std::string::npos || !IsEditable(root)) { root = upper = fore = end = -1; return IkJoint::None; }
        return IkJoint::Root;
    }
    if (cn.find("Thigh") != std::string::npos) { upper = fore = end = -1; return IkJoint::None; }   // hip = pelvis: later
    if (chainBone == fore) return IkJoint::Mid;
    return IkJoint::End;
}

void EditorDoc::IkBegin(int bone, float t) {
    ikFeet0Set_ = false;   // 2026-12-08: a new gesture (IkMoveFoot)
    ikSwivelSet_ = false;   // 2026-12-08 (review): and its knee / elbow turn (IkMoveJoint)
    int r, u, f, h;
    ikBaseHand_ = -1;
    ikKind_ = IkJoint::None;
    IkJoint kind = IkHandle(bone, r, u, f, h);
    if (kind == IkJoint::Spine) {
        std::vector<FTr> shown;
        ComponentPose(t, shown, false, true);
        ikBody_ = shown;
        ikPendBase_ = pending_;
        ikPelRot_ = clip_.pelvisRot;
        ikBaseHand_ = h;
        ikKind_ = kind;
        return;
    }
    if (kind == IkJoint::None) {   // compatibility: a chain bone without its own handle (e.g. thigh) -> the hand or the foot
        if (!IkChain(bone, u, f, h)) return;
        kind = IkJoint::End;
        r = -1;
    }
    std::vector<FTr> cs;
    // base without the leg weight: the key must not be attenuated twice; for a leg: without the pelvis offset,
    // which rewrites thigh and calf (2026-11-25 fix: the gesture was fighting it)
    ComponentPose(t, cs, false, true, !IsLegBone(skel_.names[u]));
    ikBody_ = cs;            // P6 lot 2: whole pose, for the spine that follows the hand
    ikPendBase_ = pending_;
    ikShown_.clear();
    if (IsLegBone(skel_.names[u])) ComponentPose(t, ikShown_, false, true);
    const FTr id{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0};
    const int pu = skel_.parents[u];
    ikBase_[0] = pu >= 0 ? cs[pu] : id;
    ikBase_[1] = cs[u];
    ikBase_[2] = cs[f];
    ikBase_[3] = cs[h];
    if (r >= 0) {
        const int pr = skel_.parents[r];
        ikBaseRoot_[0] = pr >= 0 ? cs[pr] : id;
        ikBaseRoot_[1] = cs[r];
    }
    ikBaseHand_ = h;
    ikKind_ = kind;
}

namespace {
// rotation r (component space) around the pivot applied to a transform: position and rotation carried rigidly
FTr Carry(const FTr& x, Quat r, const FTr& pivot) {
    FTr o = x;
    float v[3] = {x.px - pivot.px, x.py - pivot.py, x.pz - pivot.pz};
    QRotVec(r, v[0], v[1], v[2]);
    o.px = pivot.px + v[0]; o.py = pivot.py + v[1]; o.pz = pivot.pz + v[2];
    const Quat q = QNorm(QMul(r, TrQ(x)));
    o.qx = q.x; o.qy = q.y; o.qz = q.z; o.qw = q.w;
    return o;
}
} // namespace

bool EditorDoc::IkMoveJoint(int bone, const float target[3], bool keepEnd, bool keepOrient, float t) {
    int r, u, f, h;
    const IkJoint kind = IkHandle(bone, r, u, f, h);
    if (kind == IkJoint::None) return false;
    if (kind == IkJoint::End) {
        if (rig_.Ok() && IsLegBone(skel_.names[u])) {
            float off[3], rot[3];
            PelvisOffset(t, off);
            PelvisRot(t, rot);
            if (lockKnee || off[0] != 0.f || off[1] != 0.f || off[2] != 0.f || rot[0] != 0.f || rot[1] != 0.f || rot[2] != 0.f)
                return IkMoveFoot(h, target, keepOrient, t);
        }
        return IkMoveHand(h, target, 0.f, keepOrient, t);
    }
    if (ikBaseHand_ != h || ikKind_ != kind) IkBegin(bone, t);   // no gesture running: the current pose is the base
    if (kind == IkJoint::Spine) {
        std::vector<int> chain;
        std::vector<float> maxDeg;
        int joint;
        const int n = BoneCount();
        if (!SpineChain(bone, chain, maxDeg, joint) || (int)ikBody_.size() != n) return false;
        // from the pose of the gesture start each time (the result does not depend on the mouse path)
        for (int b : chain) {
            auto it = ikPendBase_.find(b);
            if (it != ikPendBase_.end()) pending_[b] = it->second; else pending_.erase(b);
        }
        clip_.pelvisRot = ikPelRot_;
        if (!rotPending_) { rotBefore_ = ikPelRot_; rotPending_ = true; }
        // 2026-12-06 (owner: the back came out all twisted, bone by bone solving): ONE turn, square to the line from the
        // chain's base to the joint pulled, shared equally by the bones: a smooth bend, no twist of its own
        const bool headToo = chain.size() > 1 && chain.back() == joint;
        const size_t bend = headToo ? chain.size() - 1 : chain.size();
        const FTr base = ikBody_[chain.front()];
        float limit = 0.f;
        for (size_t c = 0; c < bend; c++) limit += maxDeg[c];
        std::vector<FTr> P;
        std::vector<char> in(n);
        Quat total = QIdent;
        auto apply = [&]() {
            P = ikBody_;
            const Quat share = QSlerp(QIdent, total, 1.f / (float)bend);
            for (size_t c = 0; c < bend; c++) {
                const int b = chain[c];
                std::fill(in.begin(), in.end(), (char)0);
                in[b] = 1;
                for (int i = b + 1; i < n; i++) if (skel_.parents[i] >= 0 && in[skel_.parents[i]]) in[i] = 1;
                const FTr pivot = P[b];
                for (int i = 0; i < n; i++) if (in[i]) P[i] = Carry(P[i], share, pivot);
            }
        };
        for (int iter = 0; iter < 12; iter++) {
            apply();
            const float a[3] = {P[joint].px - base.px, P[joint].py - base.py, P[joint].pz - base.pz};
            const float w[3] = {target[0] - base.px, target[1] - base.py, target[2] - base.pz};
            total = QNorm(QMul(ShortestArc(a, w), total));
            if (total.w < 0.f) total = Quat{-total.x, -total.y, -total.z, -total.w};
            const float ang = 2.f * std::acos(std::min(1.f, total.w)) * 57.29578f;
            if (ang > limit) total = QSlerp(QIdent, total, limit / ang);
        }
        apply();
        if (headToo) {   // the head carries the neck's turn on by half
            Quat half = QSlerp(QIdent, total, 0.5f);
            const float ang = 2.f * std::acos(std::min(1.f, std::fabs(half.w))) * 57.29578f;
            if (ang > maxDeg.back()) half = QSlerp(QIdent, half, maxDeg.back() / ang);
            P[joint] = Carry(P[joint], half, P[joint]);
        }
        if (bend > 0 && chain.front() == PelvisBone()) PelvisRotBy(QSlerp(QIdent, total, 1.f / (float)bend), t);
        for (int b : chain) {   // parents first
            if (b == PelvisBone()) continue;
            const int p = skel_.parents[b];
            SetPending(b, QMul(QInv(p >= 0 ? TrQ(P[p]) : QIdent), TrQ(P[b])));
        }
        return true;
    }
    const FTr& bp = ikBase_[0];
    const FTr& bu = ikBase_[1];
    const FTr& bf = ikBase_[2];
    const FTr& bh = ikBase_[3];
    const float handPos[3] = {bh.px, bh.py, bh.pz};
    Quat qu, qf, qh;
    if (kind == IkJoint::Mid) {
        if (keepEnd) {   // the elbow turns around the shoulder -> hand axis; the hand does not move
            float delta = SwivelToward(bu, bf, bh, target);
            float off[3] = {0.f, 0.f, 0.f};
            PelvisOffset(t, off);
            float rot[3];
            PelvisRot(t, rot);
            if (IsLegBone(skel_.names[u]) && (off[0] != 0.f || off[1] != 0.f || off[2] != 0.f || rot[0] != 0.f || rot[1] != 0.f || rot[2] != 0.f)) {
                // 2026-12-06: the target is on the leg as shown (pelvis moved): the turn is read there, from where the
                // gesture began
                const std::map<int, Quat> kept = pending_;
                pending_ = ikPendBase_;
                std::vector<FTr> shown;
                ComponentPose(t, shown, false);
                pending_ = kept;
                delta = SwivelToward(shown[u], shown[f], shown[h], target);
            }
            if (!std::isfinite(delta)) return false;
            {   // 2026-12-08: a knee / an elbow goes round its line only so far (kKneeSwivelMax / kElbowSwivelMax)
                // review 2026-12-08: the turn is followed through the gesture (unwrapped), so a target taken round past
                // the opposite side keeps the knee at its limit instead of flipping it to the other one
                if (ikSwivelSet_) {
                    while (delta - ikSwivel_ > 180.f) delta -= 360.f;
                    while (delta - ikSwivel_ < -180.f) delta += 360.f;
                }
                ikSwivel_ = delta;
                ikSwivelSet_ = true;
                const float most = IsLegBone(skel_.names[u]) ? kKneeSwivelMax : kElbowSwivelMax;
                delta = delta > most ? most : delta < -most ? -most : delta;
            }
            if (!SolveTwoBoneIK(bu, bf, bh, handPos, delta, keepOrient, qu, qf, qh)) return false;
            SetPending(u, QMul(QInv(TrQ(bp)), qu));
            SetPending(f, QMul(QInv(qu), qf));
            if (keepOrient) SetPending(h, QMul(QInv(qf), qh));
            return true;
        }
        // free elbow: the arm points at the target, the forearm keeps its local rotation, the hand follows
        float off[3], rot[3];
        PelvisOffset(t, off);
        PelvisRot(t, rot);
        if (IsLegBone(skel_.names[u]) && (off[0] != 0.f || off[1] != 0.f || off[2] != 0.f || rot[0] != 0.f || rot[1] != 0.f || rot[2] != 0.f)) {
            // the target is on the leg as shown: the thigh's turn is read there, then given to the leg being posed
            const std::map<int, Quat> kept = pending_;
            pending_ = ikPendBase_;
            std::vector<FTr> shown;
            ComponentPose(t, shown, false);
            pending_ = kept;
            Quat aimed;
            if (!AimBone(shown[u], shown[f], target, aimed)) return false;
            qu = QNorm(QMul(QMul(aimed, QInv(TrQ(shown[u]))), TrQ(bu)));
        } else if (!AimBone(bu, bf, target, qu)) return false;
        SetPending(u, QMul(QInv(TrQ(bp)), qu));
        if (keepOrient) {
            const Quat rot = QMul(qu, QInv(TrQ(bu)));
            qf = QNorm(QMul(rot, TrQ(bf)));
            SetPending(h, QMul(QInv(qf), TrQ(bh)));
        }
        return true;
    }
    // shoulder: the clavicle points the shoulder at the target; the arm is carried rigidly
    const FTr& bcp = ikBaseRoot_[0];
    const FTr& bc = ikBaseRoot_[1];
    Quat qc;
    if (!AimBone(bc, bu, target, qc)) return false;
    const Quat rot = QMul(qc, QInv(TrQ(bc)));
    const FTr cu = Carry(bu, rot, bc), cf = Carry(bf, rot, bc), ch = Carry(bh, rot, bc);
    SetPending(r, QMul(QInv(TrQ(bcp)), qc));
    if (keepEnd) {   // the arm is solved again to bring the hand back to its start position (zero elbow delta)
        if (!SolveTwoBoneIK(cu, cf, ch, handPos, 0.f, false, qu, qf, qh)) return false;
        SetPending(u, QMul(QInv(qc), qu));
        SetPending(f, QMul(QInv(qu), qf));
        if (keepOrient) SetPending(h, QMul(QInv(qf), TrQ(bh)));
        return true;
    }
    if (keepOrient) SetPending(h, QMul(QInv(TrQ(cf)), TrQ(bh)));
    return true;
}

bool EditorDoc::IkMoveHand(int handBone, const float target[3], float elbowDeltaDeg, bool keepHandWorld, float t) {
    int u, f, h;
    if (!IkChain(handBone, u, f, h) || !IsEditable(u) || !IsEditable(f) || !IsEditable(h)) return false;
    if (ikBaseHand_ != h) IkBegin(h, t);   // no gesture running: the current pose is the base
    Quat qu, qf, qh;
    // always from the gesture base: the result does not depend on the mouse path
    if (!SolveTwoBoneIK(ikBase_[1], ikBase_[2], ikBase_[3], target, elbowDeltaDeg, keepHandWorld, qu, qf, qh)) return false;
    SetPending(u, QMul(QInv(TrQ(ikBase_[0])), qu));
    SetPending(f, QMul(QInv(qu), qf));
    if (keepHandWorld) SetPending(h, QMul(QInv(qf), qh));   // otherwise the local rotation of the hand is unchanged: it follows the forearm
    return true;
}

// 2026-12-07 (IK review): with the pelvis moved, a foot was solved on the unmoved hip: the leg there was often straight,
// and the knee jumped by tens of cm between two mouse moves. The leg is now solved as it is shown, then turned into the
// keys that give that result once the pelvis is moved. "Lock knee" solves on the same shown leg, the knee fixed.
bool EditorDoc::IkMoveFoot(int footBone, const float target[3], bool keepOrient, float t) {
    int u, f, h;
    if (!IkChain(footBone, u, f, h) || !IsEditable(u) || !IsEditable(f) || !IsEditable(h)) return false;
    const int s = LegSide(footBone), n = BoneCount();
    if (ikBaseHand_ != h || (int)ikShown_.size() != n) IkBegin(h, t);
    if (s < 0 || (int)ikShown_.size() != n) return false;
    float off[3], rot[3];
    PelvisOffset(t, off);
    PelvisRot(t, rot);
    const bool moved = off[0] != 0.f || off[1] != 0.f || off[2] != 0.f || rot[0] != 0.f || rot[1] != 0.f || rot[2] != 0.f;
    float aim[3] = {target[0], target[1], target[2]};
    // 2026-12-08 (review): the slide below only for a foot already on the deck, or with "Feet snap the board" off: on a
    // clip without boardFeet and the snap on, writing a slide attached the foot and snapped its sole onto the deck
    if (!ikFeet0Set_) { ikFeet0_ = FeetAt(t); ikFeet0Set_ = true; }
    const bool canSlide = moved && !lockKnee && (ikFeet0_.Side(s) || !ikFeet0_.snap);
    Quat soleQ = TrQ(ikShown_[h]);   // the foot whose sole plane takes the slide (withinReach); the solved one below
    // the keys act before the pelvis move: with a moved pelvis the ankle stays within the reach of the unmoved hip too
    auto withinReach = [&](float p[3]) {
        if (!moved) return;
        const FTr &H = ikBase_[1], &K = ikBase_[2], &F = ikBase_[3];
        auto len = [](float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); };
        const float reach = 0.99f * (len(K.px - H.px, K.py - H.py, K.pz - H.pz) + len(F.px - K.px, F.py - K.py, F.pz - K.pz));
        auto clampR = [&](float q[3]) {   // the nearest point within the reach
            const float d = len(q[0] - H.px, q[1] - H.py, q[2] - H.pz);
            if (!(d > reach && d > 1e-3f)) return;
            const float k = reach / d;
            q[0] = H.px + (q[0] - H.px) * k; q[1] = H.py + (q[1] - H.py) * k; q[2] = H.pz + (q[2] - H.pz) * k;
        };
        if (!canSlide || !(len(p[0] - H.px, p[1] - H.py, p[2] - H.pz) > reach)) { clampR(p); return; }
        // 2026-12-08: a free pull out of reach: the keys stop where what is left lies (as far as the reach allows) in the
        // foot's sole plane, so the foot's slide (applied in that plane, see IkMoveFoot) carries it the rest of the way.
        // Moved toward the target across the sole a few times, kept in reach each time: no jump where the reach ends.
        float nrm[3] = {1.f, 0.f, 0.f};   // the sole's up = the foot bone's X
        QRotVec(soleQ, nrm[0], nrm[1], nrm[2]);
        const float want[3] = {p[0], p[1], p[2]};
        clampR(p);
        for (int it = 0; it < 60; it++) {
            const float a = nrm[0] * (want[0] - p[0]) + nrm[1] * (want[1] - p[1]) + nrm[2] * (want[2] - p[2]);
            for (int k = 0; k < 3; k++) p[k] += a * nrm[k];
            clampR(p);
        }
    };
    withinReach(aim);
    const FTr &T = ikShown_[u], &K = ikShown_[f], &F = ikShown_[h];
    Quat qu, qf, qh;
    std::vector<FTr> want = ikShown_;
    float ankle[3], knee[3] = {K.px, K.py, K.pz};
    if (lockKnee) {
        if (!SolveLockedKnee(T, K, F, aim, keepOrient, qu, qf, qh, ankle)) return false;
        withinReach(ankle);   // the point on the ball around the shown knee can be further than the aim
    } else {
        if (!SolveTwoBoneIK(T, K, F, aim, 0.f, keepOrient, qu, qf, qh)) return false;
        if (canSlide && !keepOrient) {   // review 2026-12-08: the foot turns with the calf: once more, on the solved sole
            soleQ = qh;
            for (int k = 0; k < 3; k++) aim[k] = target[k];
            withinReach(aim);
            if (!SolveTwoBoneIK(T, K, F, aim, 0.f, keepOrient, qu, qf, qh)) return false;
        }
        float up[3] = {K.px - T.px, K.py - T.py, K.pz - T.pz}, low[3] = {F.px - K.px, F.py - K.py, F.pz - K.pz};
        QRotVec(QMul(qu, QInv(TrQ(T))), up[0], up[1], up[2]);
        QRotVec(QMul(qf, QInv(TrQ(K))), low[0], low[1], low[2]);
        knee[0] = T.px + up[0]; knee[1] = T.py + up[1]; knee[2] = T.pz + up[2];
        for (int k = 0; k < 3; k++) ankle[k] = knee[k] + low[k];
        // the keys decide the ankle, and a moved pelvis gives way to it (PelvisReachScale): the foot goes where it is
        // pulled, the shown leg only says on which side the knee is
        if (moved) for (int k = 0; k < 3; k++) ankle[k] = aim[k];
    }
    auto place = [](FTr& x, Quat q, const float* p) { x.qx = q.x; x.qy = q.y; x.qz = q.z; x.qw = q.w; x.px = p[0]; x.py = p[1]; x.pz = p[2]; };
    const float hip[3] = {T.px, T.py, T.pz};
    place(want[u], qu, hip);
    place(want[f], qf, knee);
    place(want[h], qh, ankle);
    const float kneeDeg = FeetAt(t).knee[s];
    if (kneeDeg != 0.f) {   // the clip's knee turn is applied after the keys: taken out of what the keys must give
        float back[2] = {0.f, 0.f};
        back[s] = -kneeDeg;
        ApplyKneeOut(want.data(), rig_, back);
    }
    Quat thigh = TrQ(want[u]), calf = TrQ(want[f]);
    if (moved) {
        const float a[3] = {want[h].px, want[h].py, want[h].pz}, kn[3] = {want[f].px, want[f].py, want[f].pz};
        std::vector<FTr> posed;
        if (FindLegUnderPelvis(s, ikBody_, a, kn, qh, off, rot, thigh, calf, posed) >= 1e30f) return false;
    }
    SetPending(u, QMul(QInv(TrQ(ikBase_[0])), thigh));
    SetPending(f, QMul(QInv(thigh), calf));
    SetPending(h, QMul(QInv(calf), qh));
    // 2026-12-08 (owner: the knee could not be straightened under a lowered pelvis; owner chose this way): the keys put
    // the foot within the reach of the unmoved hip only. What they cannot reach goes into the foot's slide (in its sole
    // plane, applied after the pelvis, in game too): forward, back and sideways up to kFootSlideMax, not along the sole.
    // Each step of the gesture starts again from the slide the foot had when it began.
    if (canSlide) {
        BoardFeet w = FeetAt(t);
        if (w.slide[s][0] != ikFeet0_.slide[s][0] || w.slide[s][1] != ikFeet0_.slide[s][1]) {
            w.slide[s][0] = ikFeet0_.slide[s][0];
            w.slide[s][1] = ikFeet0_.slide[s][1];
            StoreFeet(s, t, w);
        }
        std::vector<FTr> keyed;
        ComponentPose(t, keyed, false, true);
        const float gx = keyed[h].px - target[0], gy = keyed[h].py - target[1], gz = keyed[h].pz - target[2];
        if (gx * gx + gy * gy + gz * gz > 0.5f * 0.5f) BoardSlideTo(s, target, t);
    }
    std::vector<FTr> now;
    ComponentPose(t, now, false, true);
    const float dx = now[h].px - target[0], dy = now[h].py - target[1], dz = now[h].pz - target[2];
    const float kx = now[f].px - K.px, ky = now[f].py - K.py, kz = now[f].pz - K.pz;
    if (lockKnee && (std::sqrt(dx * dx + dy * dy + dz * dz) > 1.f || std::sqrt(kx * kx + ky * ky + kz * kz) > 1.f)) kneeLimited_ = true;
    return true;
}

float EditorDoc::FindLegUnderPelvis(int s, const std::vector<FTr>& base, const float ankle[3], const float knee[3], Quat qf,
                                    const float off[3], const float rot[3], Quat& qt, Quat& qc, std::vector<FTr>& posed) const {
    const int th = rig_.thigh[s], ca = rig_.calf[s], ft = rig_.foot[s];
    // the knee side is found by trying: turn the solved chain about hip -> ankle, apply the offset and
    // keep the turn that brings the knee nearest (every 10 deg, then ever finer around the best)
    auto miss = [&](float swivel, Quat& a, Quat& b) {
        Quat h;
        if (!SolveTwoBoneIK(base[th], base[ca], base[ft], ankle, swivel, false, a, b, h)) return 1e30f;
        std::vector<FTr> p = base;
        // the child's position, carried by the parent's new rotation
        auto carry = [&](int parent, int child, Quat q) {
            float v[3] = {base[child].px - base[parent].px, base[child].py - base[parent].py, base[child].pz - base[parent].pz};
            QRotVec(QInv(TrQ(base[parent])), v[0], v[1], v[2]);
            QRotVec(q, v[0], v[1], v[2]);
            p[child].px = p[parent].px + v[0]; p[child].py = p[parent].py + v[1]; p[child].pz = p[parent].pz + v[2];
        };
        auto turn = [&](int bone, Quat q) { p[bone].qx = q.x; p[bone].qy = q.y; p[bone].qz = q.z; p[bone].qw = q.w; };
        turn(th, a); turn(ca, b); turn(ft, qf);
        carry(th, ca, a);
        carry(ca, ft, b);
        ApplyPelvisOffset(p.data(), (int)p.size(), rig_, off);
        ApplyPelvisRotation(p.data(), (int)p.size(), rig_, rot);
        const float x = p[ca].px - knee[0], y = p[ca].py - knee[1], z = p[ca].pz - knee[2];
        const float d2 = x * x + y * y + z * z;
        posed = std::move(p);
        return d2;
    };
    float best = 0.f, bestMiss = 1e30f;
    for (float step = 10.f, from = -180.f, to = 180.f; step > 0.01f; from = best - step, to = best + step, step *= 0.2f)
        for (float d = from; d <= to + step * 0.5f; d += step) {
            Quat a, b;
            const float m = miss(d, a, b);
            if (m < bestMiss) { bestMiss = m; best = d; }
        }
    if (bestMiss < 1e30f) miss(best, qt, qc);
    return bestMiss;
}

// ------------------------------------------------------------------ timeline rows
std::vector<EditorDoc::KeyRow> EditorDoc::KeyRows(bool allEditable) const {
    std::vector<KeyRow> rows;
    int groupRow[2] = {-1, -1};
    const int n = BoneCount();
    for (int b = 0; b < n; b++) {
        const std::string& name = skel_.names[b];
        const bool tracked = TrackOf(b) != nullptr;
        if (!tracked && !(allEditable && IsEditable(b)) && !HasFeetRow(b)) continue;
        const int side = Side(name);
        if (side >= 0 && IsHandGroup(name)) {
            if (groupRow[side] < 0) {
                KeyRow r;
                r.label = side == 0 ? "L Hand" : "R Hand";
                r.primary = -1;
                for (int i = 0; i < n; i++) {
                    if (Side(skel_.names[i]) != side || !IsHandGroup(skel_.names[i])) continue;
                    r.bones.push_back(i);
                    if (skel_.names[i].size() >= 5 && skel_.names[i].compare(skel_.names[i].size() - 5, 5, "_Hand") == 0) r.primary = i;
                }
                if (r.primary < 0) r.primary = b;
                groupRow[side] = (int)rows.size();
                rows.push_back(std::move(r));
            }
            continue;
        }
        rows.push_back(KeyRow{Short(name), {b}, b});
    }
    const int pel = PelvisBone();   // P6 lot 2: the pelvis offset keys
    if (pel >= 0 && (!clip_.pelvis.empty() || !clip_.pelvisRot.empty() || allEditable)) rows.push_back(KeyRow{"Pelvis", {pel}, pel});
    return rows;
}

std::vector<float> EditorDoc::KeyTimesBones(const std::vector<int>& bones) const {
    std::vector<float> v;
    for (int b : bones)
        for (float t : KeyTimes(b)) {
            bool dup = false;
            for (float x : v) if (std::fabs(x - t) < kKeyEps) dup = true;
            if (!dup) v.push_back(t);
        }
    std::sort(v.begin(), v.end());
    return v;
}

bool EditorDoc::MoveKeysBones(const std::vector<int>& bones, float from, float to) {
    LockGuard lockGuard{*this};   // 2026-11-26: locked start and end, after the change
    if (!std::isfinite(to) || to < 0.f || to > clip_.duration) return false;
    if (std::fabs(from - to) < kKeyEps) return true;
    if (LockedAt(from) || LockedAt(to)) return false;   // 2026-11-26: a locked key does not move, nothing moves onto it
    std::vector<std::vector<PosKey>*> lists;
    std::vector<int> tracks;
    for (int b : bones) {
        for (std::vector<PosKey>* list : PosLists(b))
            if (b >= 0 && std::find(lists.begin(), lists.end(), list) == lists.end()) lists.push_back(list);
        if (!KeyEditable(b)) continue;   // never the locked tracks
        const int ti = TrackIndex(b);
        if (ti >= 0) tracks.push_back(ti);
    }
    bool found = false;
    auto check = [&](const auto& keys) {   // false: a key is at both times
        bool hasFrom = false, hasTo = false;
        for (auto& k : keys) { if (std::fabs(k.t - from) < kKeyEps) hasFrom = true; if (std::fabs(k.t - to) < kKeyEps) hasTo = true; }
        found = found || hasFrom;
        return !(hasFrom && hasTo);
    };
    for (int ti : tracks) if (!check(clip_.tracks[ti].keys)) return false;
    for (auto* list : lists) if (!check(*list)) return false;
    if (!found) return false;
    auto move = [&](auto& keys) {
        for (auto& k : keys) if (std::fabs(k.t - from) < kKeyEps) k.t = to;
        std::sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.t < b.t; });
    };
    for (int ti : tracks) move(clip_.tracks[ti].keys);
    for (auto* list : lists) move(*list);
    return true;
}

void EditorDoc::DeleteKeysBones(const std::vector<int>& bones, float t) {
    LockGuard lockGuard{*this};   // 2026-11-26: locked start and end, after the change
    for (int b : bones) if (KeyEditable(b) || (b >= 0 && b == PelvisBone()) || HasFeetRow(b)) DeleteKeysAt(t, b);   // never the locked tracks
}


// ------------------------------------------------------------------ P6: copy a clip to another variant
void EditorDoc::RetargetVariant(const FigureVariant& v) {
    LockGuard lockGuard{*this};   // 2026-11-26: locked start and end, after the change
    ClearClipboard();   // another variant: copy / paste stays inside one clip
    Clip c = clip_;
    const bool before = AuthorMirrored(c);
    SetClipVariant(c, v);
    c.link.clear();   // a new clip: its landing is its own
    const bool after = AuthorMirrored(c);
    if (before != after && HasSkeleton()) {
        std::vector<Track> out;
        for (const Track& tr : c.tracks) {
            int b = -1;
            for (int i = 0; i < BoneCount(); i++) if (skel_.names[i] == tr.bone) { b = i; break; }
            if (b < 0 || b >= (int)map_.other.size() || b >= (int)map_.conv.size()) { out.push_back(tr); continue; }
            const int o = map_.other[b], p = skel_.parents[b];
            const int cb = map_.conv[b];
            const int cp = (c.mode == Mode::Replace && p >= 0 && p < (int)map_.conv.size()) ? map_.conv[p] : cb;
            Track t2 = tr;
            t2.bone = skel_.names[o];
            t2.index = o;
            for (Key& k : t2.keys) k.q = MirrorKey(k.q, cp, cb);
            out.push_back(std::move(t2));
        }
        c.tracks = std::move(out);
        // P6 lot 2: the pelvis offset changes side along the hip axis
        std::vector<FTr> cs;
        ComponentPose(0.f, cs, true);
        float hip[3];
        if (HipAxis(cs.data(), rig_, hip)) for (auto& k : c.pelvis) MirrorOffset(hip, k.v);
        if (HipAxis(cs.data(), rig_, hip)) for (auto& k : c.pelvisRot) { MirrorOffset(hip, k.v); for (float& x : k.v) x = -x; }
        // 2026-12-05: the board feet (constants and keys) change side too
        if (rig_.Ok()) {
            BoardFeet m = MirrorBoardFeet(cs.data(), rig_, clip_.boardFeet);
            m.snap = clip_.boardFeet.snap;
            c.boardFeet = m;
            for (int s = 0; s < 2; s++) {
                const int o = 1 - s;
                c.feetA[o] = clip_.feetA[s];
                c.feetB[o] = clip_.feetB[s];
                c.feetC[o] = clip_.feetC[s];
                for (size_t i = 0; i < c.feetA[o].size(); i++) {
                    BoardFeet one;
                    one.knee[s] = clip_.feetA[s][i].v[0];
                    one.slide[s][0] = clip_.feetA[s][i].v[1];
                    one.slide[s][1] = clip_.feetA[s][i].v[2];
                    one.turn[s] = clip_.feetB[s][i].v[0];
                    one.lift[s] = clip_.feetB[s][i].v[1];
                    one.roll[s] = clip_.feetB[s][i].v[2];
                    const BoardFeet r = MirrorBoardFeet(cs.data(), rig_, one);
                    c.feetA[o][i].v[0] = r.knee[o]; c.feetA[o][i].v[1] = r.slide[o][0]; c.feetA[o][i].v[2] = r.slide[o][1];
                    c.feetB[o][i].v[0] = r.turn[o]; c.feetB[o][i].v[1] = r.lift[o]; c.feetB[o][i].v[2] = r.roll[o];
                }
            }
        }
    }
    if (!StateLoops(v.state)) { c.loop = false; c.hold = false; c.drive = Drive::Time; }
    clip_ = std::move(c);
    variant_ = v;
    pending_.clear();
}

int EditorDoc::SeedKeys() {
    LockGuard lockGuard{*this};   // 2026-11-26: locked start and end, after the change
    if (!HasFigure() || !clip_.tracks.empty() || !IsTrickClip() || !HasSkeleton()) return 0;
    std::vector<float> times{0.f};
    for (int ph : {2, 4}) {   // flip, landing
        const float pt = PhaseStart(ph);
        if (pt <= 0.f || pt > clip_.duration) continue;
        bool near = false;
        for (float t : times) if (std::fabs(t - pt) < 1.5f / 30.f) near = true;
        if (!near) times.push_back(pt);
    }
    int count = 0;
    for (int b = 0; b < BoneCount(); b++) {
        if (!IsEditable(b)) continue;
        Track tr;
        tr.bone = skel_.names[b];
        tr.index = b;
        for (float t : times) {
            const Quat o = OriginFor(b, t);
            tr.keys.push_back(Key{t, KeyForOrigin(o, -1, o), true});
            count++;
        }
        clip_.tracks.push_back(std::move(tr));
    }
    return count;
}

// ------------------------------------------------------------------ "Feet snap the board" on / off (2026-12-05)
bool EditorDoc::BakeLeg(int s, float at, float tau, std::vector<std::pair<int, Key>>& out, bool keepTracks, float* kneeOut) {
    bool exact = true;
    if (kneeOut) *kneeOut = 0.f;
    const BoardFeet none;
    std::vector<FTr> seen, base;
    ComponentPose(at, seen, false);
    feetOverride_ = &none;
    ComponentPose(at, base, false, false, false);   // without the pelvis offset: it is applied after the keys
    feetOverride_ = nullptr;
    float off[3];
    PelvisOffset(at, off);
    float rot[3];
    PelvisRot(at, rot);
    const bool moved = off[0] != 0.f || off[1] != 0.f || off[2] != 0.f || rot[0] != 0.f || rot[1] != 0.f || rot[2] != 0.f;
    const int th = rig_.thigh[s], ca = rig_.calf[s], ft = rig_.foot[s], toe = rig_.toe[s];
    Quat qt = TrQ(seen[th]), qc = TrQ(seen[ca]);
    const Quat qf = TrQ(seen[ft]);
    if (moved) {   // the pelvis offset keeps the feet: reach the same ankle and knee from the unmoved hip
        const float ankle[3] = {seen[ft].px, seen[ft].py, seen[ft].pz}, knee[3] = {seen[ca].px, seen[ca].py, seen[ca].pz};
        std::vector<FTr> posed;   // the last try, after the pelvis move
        const float bestMiss = FindLegUnderPelvis(s, base, ankle, knee, qf, off, rot, qt, qc, posed);
        if (bestMiss >= 1e30f) return false;
        auto len = [&](const float* a, const FTr& b) { return std::sqrt((a[0] - b.px) * (a[0] - b.px) + (a[1] - b.py) * (a[1] - b.py) + (a[2] - b.pz) * (a[2] - b.pz)); };
        const float hipAt[3] = {base[th].px, base[th].py, base[th].pz}, kneeAt[3] = {base[ca].px, base[ca].py, base[ca].pz};
        if (len(ankle, base[th]) > len(hipAt, base[ca]) + len(kneeAt, base[ft]) - 0.02f) exact = false;
        // 2026-12-06 (owner clip BS Smith _5): a nearly straight leg under a far moved and turned pelvis cannot put the
        // knee on every side with leg keys. The clip's knee turn (applied after the pelvis, as ApplyKneeOut) completes
        // them; without it (kneeOut null) or beyond its range, say so
        float twistAxis[3] = {0.f, 0.f, 1.f}, kneeTurn = 0.f;
        if (bestMiss > 0.2f * 0.2f) {
            const FTr &H = posed[th], &K = posed[ca], &F = posed[ft], &O = posed[rig_.thigh[1 - s]];
            float u[3] = {F.px - H.px, F.py - H.py, F.pz - H.pz};
            const float l = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            float v[3] = {K.px - H.px, K.py - H.py, K.pz - H.pz}, w[3] = {knee[0] - H.px, knee[1] - H.py, knee[2] - H.pz};
            if (kneeOut && l > 1.f) {
                for (float& x : u) x /= l;
                const float vu = v[0] * u[0] + v[1] * u[1] + v[2] * u[2], wu = w[0] * u[0] + w[1] * u[1] + w[2] * u[2];
                for (int k = 0; k < 3; k++) { v[k] -= vu * u[k]; w[k] -= wu * u[k]; }
                const float c[3] = {v[1] * w[2] - v[2] * w[1], v[2] * w[0] - v[0] * w[2], v[0] * w[1] - v[1] * w[0]};
                const float rad = std::atan2(c[0] * u[0] + c[1] * u[1] + c[2] * u[2], v[0] * w[0] + v[1] * w[1] + v[2] * w[2]);
                // ApplyKneeOut's sign: + moves the knee away from the other leg
                const float t[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
                const float sign = t[0] * (H.px - O.px) + t[1] * (H.py - O.py) + t[2] * (H.pz - O.pz) < 0.f ? -1.f : 1.f;
                const float deg = rad * 57.29578f * sign;
                // what is left once turned: the ankle and the knee's distance to the hip are not changed by it
                const float lv = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), lw = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                if (std::fabs(deg) <= kKneeOutMax && std::fabs(lv - lw) < 0.2f && std::fabs(vu - wu) < 0.2f) {
                    *kneeOut = deg;
                    kneeTurn = rad;
                    for (int k = 0; k < 3; k++) twistAxis[k] = u[k];
                } else exact = false;
            } else exact = false;
        }
        // the thigh and shin turned about their own length (no joint moves) as they were seen
        const float half = 0.5f * kneeTurn, sn = std::sin(half);
        const Quat turned{twistAxis[0] * sn, twistAxis[1] * sn, twistAxis[2] * sn, std::cos(half)};
        auto twist = [&](int bone, int child, Quat& q) {
            float axis[3] = {base[child].px - base[bone].px, base[child].py - base[bone].py, base[child].pz - base[bone].pz};
            QRotVec(QInv(TrQ(base[bone])), axis[0], axis[1], axis[2]);
            const float l = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
            if (l < 1.f) return;
            for (float& x : axis) x /= l;
            const Quat e = QMul(QInv(QNorm(QMul(turned, TrQ(posed[bone])))), TrQ(seen[bone]));
            const float d = e.x * axis[0] + e.y * axis[1] + e.z * axis[2];
            if (d * d + e.w * e.w < 1e-6f) return;
            q = QNorm(QMul(q, QNorm(Quat{axis[0] * d, axis[1] * d, axis[2] * d, e.w})));
        };
        twist(th, ca, qt);
        twist(ca, ft, qc);
    }
    auto keyOf = [&](int bone, Quat local) {
        if (bone >= 0) out.push_back({bone, Key{tau, KeyFor(bone, keepTracks ? TrackIndex(bone) : -1, QNorm(local), at), true}});   // -1: weight 1
    };
    const int hip = skel_.parents[th];
    keyOf(th, QMul(QInv(hip >= 0 ? TrQ(base[hip]) : QIdent), qt));
    keyOf(ca, QMul(QInv(qt), qc));
    keyOf(ft, QMul(QInv(qc), qf));
    if (toe >= 0) keyOf(toe, QMul(QInv(qf), TrQ(seen[toe])));
    return exact;
}

// ------------------------------------------------------------------ step 3b: attached / free
bool EditorDoc::FreeSide(int side, float t) const {
    if (side < 0 || side > 1 || !FeetOnBoardKind(clip_.states) || !rig_.Ok()) return false;
    if (FeetFollowGame(clip_.states)) return false;   // 2026-12-08: never free (moved from the game's foot only)
    if (!clip_.boardFeet.snap) return true;
    const BoardFeet f = FeetAt(t);
    bool legKeys = false;
    for (const Track& tr : clip_.tracks) legKeys = legKeys || (LegSide(tr.index) == side && IsLegBone(tr.bone));
    // a knee turn alone over leg keys completes a free leg (SetFeetSnap), it does not attach the foot
    const bool kneeOnly = !f.placed[side] && f.slide[side][0] == 0.f && f.slide[side][1] == 0.f && f.turn[side] == 0.f && f.lift[side] == 0.f && f.roll[side] == 0.f;
    if (f.Side(side) && !(legKeys && kneeOnly)) return false;   // attached
    if (legKeys && LegKeysFree()) return true;
    return false;   // untouched: the game's foot, moved by the board handles as before
}

bool EditorDoc::FreeLeg(int bone) const { return FeetOnBoardKind(clip_.states) != 0 && rig_.Ok() && FreeSide(LegSide(bone), editT_); }

bool EditorDoc::BoardLeg(int bone) const { return BoardFeetOn() && LegSide(bone) >= 0 && !FreeSide(LegSide(bone), editT_); }

// 2026-12-06 (owner: a re-attached foot came out deformed): the free orientation is not kept. The side's leg keys at
// this time go back to the game's leg, and the board settings put the game's foot where the free one was (turned flat
// to its direction, slid there). Nothing changes if that lands the ankle too far from it
bool EditorDoc::TryAttach(int side, float t) {
    BoardPose deck;
    if (!BoardFeetOn() || !FreeSide(side, t) || !BoardAt(t, deck)) return false;
    const int ft = rig_.foot[side], toe = rig_.toe[side] >= 0 ? rig_.toe[side] : ft;
    std::vector<FTr> now;
    ComponentPose(t, now, false);
    const float ankle[3] = {now[ft].px, now[ft].py, now[ft].pz};
    // over the deck: the middle of the foot (ankle -> ball); the ankle alone often hangs past the edge
    const float mid[3] = {0.5f * (now[ft].px + now[toe].px), 0.5f * (now[ft].py + now[toe].py), 0.5f * (now[ft].pz + now[toe].pz)};
    if (PastDeck(deck, mid) > kAttachEdge) return false;
    const Clip keep = clip_;
    const bool startFree = FreeSide(side, 0.f);
    const float at = std::clamp(std::isfinite(t) ? t : 0.f, 0.f, clip_.duration), tau = KeyTime(at);
    // the side's leg: the game's at this time (held: its leg keys go)
    for (Track& tr : clip_.tracks) {
        if (!IsLegBone(tr.bone) || LegSide(tr.index) != side || IsHold()) continue;
        tr.keys.erase(std::remove_if(tr.keys.begin(), tr.keys.end(), [&](const Key& k) { return std::fabs(k.t - tau) < kKeyEps; }), tr.keys.end());
        tr.keys.push_back(Key{tau, KeyFor(tr.index, TrackIndex(tr.index), OriginFor(tr.index, at), at), true});
        std::sort(tr.keys.begin(), tr.keys.end(), [](const Key& a, const Key& b) { return a.t < b.t; });
    }
    if (IsHold())
        clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(), [&](const Track& tr) { return IsLegBone(tr.bone) && LegSide(tr.index) == side; }), clip_.tracks.end());
    BoardFeet w = FeetAt(t);
    w.knee[side] = w.turn[side] = w.lift[side] = w.roll[side] = w.slide[side][0] = w.slide[side][1] = 0.f;
    w.placed[side] = true;
    w.on[side] = 1.f;
    {   // the turn about the deck's up from the game's foot direction to the free one's
        std::vector<FTr> base;
        BoardFeet none = w;
        none.placed[side] = false;
        feetOverride_ = &none;
        ComponentPose(t, base, false);
        feetOverride_ = nullptr;
        float axis[3];
        FootTurnAxis(base.data(), rig_, side, &deck, axis);
        float a[3] = {base[toe].px - base[ft].px, base[toe].py - base[ft].py, base[toe].pz - base[ft].pz};
        float b[3] = {now[toe].px - now[ft].px, now[toe].py - now[ft].py, now[toe].pz - now[ft].pz};
        auto flat = [&](float v[3]) { const float d = v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2]; for (int k = 0; k < 3; k++) v[k] -= d * axis[k]; };
        flat(a);
        flat(b);
        const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        const float deg = std::atan2(c[0] * axis[0] + c[1] * axis[1] + c[2] * axis[2], a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) * 57.29578f;
        if (std::isfinite(deg)) w.turn[side] = std::round(std::clamp(deg, -kFootTurnMax, kFootTurnMax));
    }
    StoreFeet(side, t, w, startFree);
    const bool locked = lockKnee;   // an exact placement of the foot as it is: "Lock knee" is for pulls only
    lockKnee = false;
    bool ok = BoardFootTo(side, ankle, t) && !FreeSide(side, t);
    lockKnee = locked;
    if (ok) {
        std::vector<FTr> placed;
        ComponentPose(t, placed, false);
        const float dx = placed[ft].px - ankle[0], dy = placed[ft].py - ankle[1], dz = placed[ft].pz - ankle[2];
        ok = std::sqrt(dx * dx + dy * dy + dz * dz) <= kAttachCm;
    }
    if (!ok) { clip_ = keep; detached_ = false; }
    return ok;
}

void EditorDoc::Detach(int side, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || FreeSide(side, t)) return;
    if (!std::isfinite(t)) t = 0.f;
    const float at = std::clamp(t, 0.f, clip_.duration), tau = KeyTime(at);
    std::vector<std::pair<int, Key>> keys;
    BakeLeg(side, at, tau, keys, true);
    for (auto& k : keys) {
        int i = TrackIndex(k.first);
        if (i < 0) {
            Track tr;
            tr.bone = skel_.names[k.first];
            tr.index = k.first;
            clip_.tracks.push_back(tr);
            i = (int)clip_.tracks.size() - 1;
            // the first key in the middle: the start keeps the game's leg
            if (autoStartKey && tau > kKeyEps) clip_.tracks[i].keys.push_back(Key{0.f, KeyFor(k.first, -1, OriginFor(k.first, 0.f), 0.f), true});
        }
        auto& list = clip_.tracks[i].keys;
        list.erase(std::remove_if(list.begin(), list.end(), [&](const Key& x) { return std::fabs(x.t - tau) < kKeyEps; }), list.end());
        list.push_back(k.second);
        std::sort(list.begin(), list.end(), [](const Key& x, const Key& y) { return x.t < y.t; });
    }
    BoardFeet w = FeetAt(t);
    w.knee[side] = w.turn[side] = w.lift[side] = w.roll[side] = w.slide[side][0] = w.slide[side][1] = 0.f;
    w.placed[side] = false;
    w.on[side] = 0.f;
    StoreFeet(side, t, w);
    detached_ = true;
}

bool EditorDoc::BoardFootRollAxis(int side, float t, float axis[3]) const {
    if (!BoardFeetOn() || side < 0 || side > 1 || rig_.toe[side] < 0) return false;
    std::vector<FTr> cs;
    ComponentPose(t, cs, false);
    const FTr &F = cs[rig_.foot[side]], &T = cs[rig_.toe[side]];
    axis[0] = T.px - F.px; axis[1] = T.py - F.py; axis[2] = T.pz - F.pz;
    const float l = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (l < 1.f) return false;
    for (int k = 0; k < 3; k++) axis[k] /= l;
    return true;
}

void EditorDoc::BoardFootRollBy(int side, float deg, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || !std::isfinite(deg)) return;
    BoardFeet w = FeetAt(t);
    const float rollMax = FeetRiseMode() ? kFootRollFreeMax : kFootRollMax;   // 2026-12-08: not seated, further
    w.roll[side] = std::clamp(w.roll[side] + deg, -rollMax, rollMax);
    StoreFeet(side, t, w);
}

bool EditorDoc::SetFeetSnap(bool on, float t) {
    if (!FeetOnBoardKind(clip_.states) || on == clip_.boardFeet.snap || BoneCount() == 0) return true;
    if (FeetFollowGame(clip_.states)) {   // 2026-12-08 (owner): only the seating on the deck changes, nothing is baked
        Checkpoint("feet snap the board");
        clip_.boardFeet.snap = on;
        return true;
    }
    bool exact = true;
    Checkpoint("feet snap the board");
    // on: the pose stays (the leg keys keep playing). 2026-12-07 (owner, Manual_RGS_regular_6: ticked again, the front
    // foot was no longer held on the board in game, the board settings being empty): a foot posed by leg keys that
    // stands on the deck is attached again with every value at zero ("on": true): in game the mod then only seats its
    // sole on the real deck where the keys put it. A foot in the air or off the deck stays free (the owner's choice per
    // foot); one the attachment would move by more than kAttachCm too.
    if (on) {
        clip_.boardFeet.snap = true;
        std::vector<float> times{0.f};
        if (!IsHold()) for (float k : KeyTimes(-1)) times.push_back(k);
        for (int s = 0; s < 2; s++) {
            bool keyed = false;
            for (const Track& tr : clip_.tracks) keyed = keyed || (IsLegBone(tr.bone) && LegSide(tr.index) == s && !tr.keys.empty());
            if (!keyed || !rig_.Ok() || clip_.boardFeet.Side(s) || !clip_.feetA[s].empty()) continue;
            const int ft = rig_.foot[s], toe = rig_.toe[s] >= 0 ? rig_.toe[s] : ft;
            bool onDeck = true;
            for (float tau : times) {
                const float at = IsHold() ? std::clamp(std::isfinite(t) ? t : 0.f, 0.f, clip_.duration) : tau;
                BoardPose deck;
                std::vector<FTr> before, after;
                clip_.boardFeet.placed[s] = false;
                ComponentPose(at, before, false);
                const float mid[3] = {0.5f * (before[ft].px + before[toe].px), 0.5f * (before[ft].py + before[toe].py), 0.5f * (before[ft].pz + before[toe].pz)};
                if (!BoardAt(at, deck) || PastDeck(deck, mid) > kAttachEdge) { onDeck = false; break; }
                clip_.boardFeet.placed[s] = true;
                ComponentPose(at, after, false);
                const float dx = after[ft].px - before[ft].px, dy = after[ft].py - before[ft].py, dz = after[ft].pz - before[ft].pz;
                if (std::sqrt(dx * dx + dy * dy + dz * dz) > kAttachCm) { onDeck = false; break; }
            }
            clip_.boardFeet.placed[s] = onDeck;
            clip_.boardFeet.on[s] = 1.f;
        }
        return true;
    }
    if (!std::isfinite(t)) t = 0.f;
    t = std::clamp(t, 0.f, clip_.duration);
    auto isLeg = [&](const std::string& n) { return IsLegBone(n); };
    for (auto it = pending_.begin(); it != pending_.end();) it = isLeg(skel_.names[it->first]) ? pending_.erase(it) : std::next(it);
    // what is seen with the board settings, at the instants the clip is keyed (0 and the one shown included)
    struct Baked { int bone; float t; Quat key; };
    std::vector<Baked> keys;
    std::vector<std::pair<float, float>> knees[2];   // per side: (key time, knee turn the leg keys could not give)
    const bool had[2] = {clip_.boardFeet.Side(0) || !clip_.feetA[0].empty(), clip_.boardFeet.Side(1) || !clip_.feetA[1].empty()};
    if (rig_.Ok() && HasBoardFeet(clip_)) {
        std::vector<float> times{0.f};
        if (!IsHold()) {
            for (float k : KeyTimes(-1)) times.push_back(k);
            times.push_back(KeyTime(t));
        }
        std::sort(times.begin(), times.end());
        times.erase(std::unique(times.begin(), times.end(), [](float a, float b) { return std::fabs(a - b) < 1e-3f; }), times.end());
        for (float tau : times) {
            const float at = IsHold() ? t : tau;   // a held pose: as seen where the user is
            for (int s = 0; s < 2; s++) {
                if (!had[s]) continue;
                std::vector<std::pair<int, Key>> out;
                float knee = 0.f;
                if (!BakeLeg(s, at, tau, out, false, &knee)) exact = false;
                knees[s].push_back({tau, knee});
                for (auto& k : out) keys.push_back(Baked{k.first, tau, k.second.q});
            }
        }
    }
    // a baked side: its former leg keys are replaced by what was seen; the other side keeps its own
    clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(), [&](const Track& tr) {
        const int side = LegSide(tr.index);
        return isLeg(tr.bone) && side >= 0 && had[side];
    }), clip_.tracks.end());
    clip_.boardFeet = BoardFeet{};
    clip_.boardFeet.snap = false;
    for (int s = 0; s < 2; s++) { clip_.feetA[s].clear(); clip_.feetB[s].clear(); clip_.feetC[s].clear(); }
    for (int s = 0; s < 2; s++) {
        bool used = false;
        for (const auto& k : knees[s]) used = used || std::fabs(k.second) >= 1e-3f;
        if (!used) continue;
        if (IsHold()) { clip_.boardFeet.knee[s] = knees[s].front().second; continue; }
        for (const auto& k : knees[s]) {
            clip_.feetA[s].push_back(PosKey{k.first, {k.second, 0.f, 0.f}, true});
            clip_.feetB[s].push_back(PosKey{k.first, {0.f, 0.f, 0.f}, true});
            clip_.feetC[s].push_back(PosKey{k.first, {1.f, 0.f, 0.f}, false});
        }
    }
    for (const Baked& k : keys) {
        int i = TrackIndex(k.bone);
        if (i < 0) {
            Track tr;
            tr.bone = skel_.names[k.bone];
            tr.index = k.bone;
            clip_.tracks.push_back(tr);
            i = (int)clip_.tracks.size() - 1;
        }
        clip_.tracks[i].keys.push_back(Key{k.t, k.key, true});
    }
    return exact;
}

// 2026-12-07 (owner, a new Manual: the front foot slid about 17 cm on the board twisted the shin in game until Feet snap
// the board was unticked and ticked again). A large slide done by the snap in game moves the foot on the game's own leg
// and folds the ankle; the same pose in leg keys with the foot only seated on the deck does not. So when a board
// gesture ends, a held Manual / Nose Manual clip keeps the slide and the turn as leg keys of that side (what Feet snap
// off then on does), and the foot stays attached with every value at zero ("on": true). The heel or toe lift and the
// roll stay board settings (the snap seats the sole, it would undo them in keys). The pose does not change; the
// gesture's own undo step covers it (no checkpoint here).
// 2026-12-08 (owner: never stop the game from holding the feet on the board): turned off, leg keys cut the foot loose
// from the game's foot. Kept for the record; a large slide may fold the ankle again (to check in game).
bool EditorDoc::SettleBoardSlide(int side, float t) {
    if (FeetFollowGame(clip_.states)) return false;
    if (side < 0 || side > 1 || !BoardFeetOn() || !IsHold() || !rig_.Ok() || !(clip_.states & (ST_Manual | ST_NoseManual))) return false;
    if (!clip_.feetA[side].empty() || FreeSide(side, t)) return false;
    BoardFeet& b = clip_.boardFeet;
    const float slide = std::sqrt(b.slide[side][0] * b.slide[side][0] + b.slide[side][1] * b.slide[side][1]);
    if (slide < 1.f && std::fabs(b.turn[side]) < 1.f) return false;   // a fine touch: the snap does it well
    const float lift = b.lift[side], roll = b.roll[side];
    const BoardFeet keep = b;
    const std::vector<Track> keepTracks = clip_.tracks;
    b.lift[side] = 0.f;
    b.roll[side] = 0.f;
    std::vector<FTr> want;
    ComponentPose(t, want, false);   // the foot slid and turned, flat on the deck: what the keys must give
    std::vector<std::pair<int, Key>> out;
    float knee = 0.f;
    const float tau = KeyTime(t);
    if (!BakeLeg(side, t, tau, out, false, &knee)) { b = keep; return false; }
    // the toes are not kept (owner: they bent more at every move): the snap bends them onto the deck every frame, so a
    // key of that bend was bent again by the next snap. Their own track, if any, stays as it was.
    const int toe = rig_.toe[side];
    clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(), [&](const Track& tr) {
        return IsLegBone(tr.bone) && LegSide(tr.index) == side && tr.index != toe;
    }), clip_.tracks.end());
    for (const auto& k : out) {
        if (k.first == toe) continue;
        int i = TrackIndex(k.first);
        if (i < 0) {
            Track tr;
            tr.bone = skel_.names[k.first];
            tr.index = k.first;
            clip_.tracks.push_back(tr);
            i = (int)clip_.tracks.size() - 1;
        }
        clip_.tracks[i].keys.push_back(Key{tau, k.second.q, true});
    }
    b.slide[side][0] = b.slide[side][1] = 0.f;
    b.turn[side] = 0.f;
    b.knee[side] = knee;
    b.placed[side] = true;
    b.on[side] = 1.f;
    // the seated foot must come out where it was: else nothing changes
    std::vector<FTr> got;
    ComponentPose(t, got, false);
    const int ft = rig_.foot[side];
    const float dx = got[ft].px - want[ft].px, dy = got[ft].py - want[ft].py, dz = got[ft].pz - want[ft].pz;
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > 1.f) { b = keep; clip_.tracks = keepTracks; return false; }
    b.lift[side] = lift;
    b.roll[side] = roll;
    return true;
}

// 2026-12-08 (owner: never stop the game from holding the feet on the board; with the snap off the foot may stand off it)
bool EditorDoc::BoardFootRiseTo(int side, const float target[3], float t) {
    if (!FeetRiseMode() || side < 0 || side > 1) return false;
    BoardFeet w = FeetAt(t);
    const int ft = rig_.foot[side];
    auto ankle = [&](float rise, float out[3]) {
        BoardFeet f = w;
        f.rise[side] = rise;
        std::vector<FTr> p;
        feetOverride_ = &f;
        ComponentPose(t, p, false);
        feetOverride_ = nullptr;
        out[0] = p[ft].px; out[1] = p[ft].py; out[2] = p[ft].pz;
        return p;
    };
    // 2026-12-08: with the automatic seating the ankle does not follow the rise while the sole is near the deck (it
    // stays seated, then comes off): the rise whose ankle reaches the target's height along the game's sole normal,
    // found by halving (that height never goes down as the rise grows)
    float A0[3], dir[3];
    {
        BoardFeet f = w;
        f.rise[side] = 0.f;
        f.slide[side][0] = f.slide[side][1] = 0.f;
        std::vector<FTr> p;
        feetOverride_ = &f;
        ComponentPose(t, p, false);
        feetOverride_ = nullptr;
        // the deck's up (the way the mod raises a foot near the deck), else the sole's normal
        BoardPose deck;
        FootLiftUp(p.data(), rig_, side, DeckFor(t, deck) ? &deck : nullptr, dir);
    }
    ankle(0.f, A0);
    auto height = [&](float rise) { float a[3]; ankle(rise, a); return (a[0] - A0[0]) * dir[0] + (a[1] - A0[1]) * dir[1] + (a[2] - A0[2]) * dir[2]; };
    const float want = (target[0] - A0[0]) * dir[0] + (target[1] - A0[1]) * dir[1] + (target[2] - A0[2]) * dir[2];
    float lo = kFootRiseMin, hi = kFootRiseMax;
    const float hLo = height(lo);
    if (want >= height(hi)) lo = hi;
    else if (want <= hLo) {   // 2026-12-09: stopped by the deck (a seated foot, or one lowered onto it): the highest rise
        float a = lo, b = hi; //            that still gives that height, not a rise that does nothing
        for (int i = 0; i < 18; i++) { const float m = 0.5f * (a + b); (height(m) <= hLo + 0.01f ? a : b) = m; }
        lo = hi = a;
    } else for (int i = 0; i < 18; i++) { const float m = 0.5f * (lo + hi); (height(m) < want ? lo : hi) = m; }
    w.rise[side] = Tenth(0.5f * (lo + hi));
    StoreFeet(side, t, w);
    return true;
}

void EditorDoc::BoardFootLiftBy(int side, float deg, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || !std::isfinite(deg)) return;
    BoardFeet w = FeetAt(t);
    w.lift[side] = std::clamp(w.lift[side] + deg, -kTipLiftMax, kHeelLiftMax);
    StoreFeet(side, t, w);
}

bool EditorDoc::OldLegKeys() const {
    if (!FeetFollowGame(clip_.states) || !rig_.Ok()) return false;
    for (const Track& tr : clip_.tracks) if (IsLegBone(tr.bone) && LegSide(tr.index) >= 0 && !tr.keys.empty()) return true;
    return false;
}

bool EditorDoc::ConvertLegKeys(float t, float* worstCm, float* worstDeg) {
    if (worstCm) *worstCm = 0.f;
    if (worstDeg) *worstDeg = 0.f;
    if (!OldLegKeys() || BoneCount() == 0) return false;
    bool side[2] = {false, false};
    std::vector<float> times;
    for (const Track& tr : clip_.tracks) {
        const int s = IsLegBone(tr.bone) ? LegSide(tr.index) : -1;
        if (s < 0 || tr.keys.empty()) continue;
        side[s] = true;
        for (const Key& k : tr.keys) times.push_back(k.t);
    }
    for (int s = 0; s < 2; s++) if (side[s]) for (const PosKey& k : clip_.feetA[s]) times.push_back(k.t);
    if (!std::isfinite(t)) t = 0.f;
    t = std::clamp(t, 0.f, clip_.duration);
    if (IsHold()) times = {t};   // one pose: as seen where the user is
    else {
        times.push_back(0.f);
        std::sort(times.begin(), times.end());
        times.erase(std::unique(times.begin(), times.end(), [](float a, float b) { return std::fabs(a - b) < kKeyEps; }), times.end());
        // 2026-12-09: a trick's legs are the game's after the catch: nothing to convert there
        if (IsTrickClip()) times.erase(std::remove_if(times.begin(), times.end(), [&](float at) { return at > 0.f && LegWeightAt(at) <= 0.f; }), times.end());
    }
    Checkpoint("leg keys to foot moves");
    for (auto it = pending_.begin(); it != pending_.end();) it = IsLegBone(skel_.names[it->first]) ? pending_.erase(it) : std::next(it);
    // what is seen now, per instant and side: ankle, foot orientation, knee
    struct Want { float ankle[3], knee[3]; Quat foot; };
    std::vector<Want> want[2];
    for (float at : times) {
        std::vector<FTr> cs;
        ComponentPose(at, cs, false);
        for (int s = 0; s < 2; s++) {
            const FTr &F = cs[rig_.foot[s]], &K = cs[rig_.calf[s]];
            want[s].push_back(Want{{F.px, F.py, F.pz}, {K.px, K.py, K.pz}, TrQ(F)});
        }
    }
    // those sides start again from the game's leg
    clip_.tracks.erase(std::remove_if(clip_.tracks.begin(), clip_.tracks.end(), [&](const Track& tr) {
        const int s = IsLegBone(tr.bone) ? LegSide(tr.index) : -1;
        return s >= 0 && side[s];
    }), clip_.tracks.end());
    BoardFeet& b = clip_.boardFeet;
    for (int s = 0; s < 2; s++) {
        if (!side[s]) continue;
        b.knee[s] = b.turn[s] = b.lift[s] = b.roll[s] = b.rise[s] = b.slide[s][0] = b.slide[s][1] = 0.f;
        b.placed[s] = false;
        b.on[s] = 1.f;
        clip_.feetA[s].clear(); clip_.feetB[s].clear(); clip_.feetC[s].clear();
    }
    // the ankle onto the target by its slide (and rise, snap off), measured: a few Gauss-Newton steps on the pose itself
    // (the heel / toe lift pivots the shoe and moves the ankle, the leg may stop at its reach)
    auto fitAnkle = [&](int s, const float target[3], float at) {
        const int ft = rig_.foot[s];
        const int nv = FeetRiseMode() ? 3 : 2;
        auto ankle = [&](const BoardFeet& f, float out[3]) {
            std::vector<FTr> p;
            feetOverride_ = &f;
            ComponentPose(at, p, false);
            feetOverride_ = nullptr;
            out[0] = p[ft].px; out[1] = p[ft].py; out[2] = p[ft].pz;
        };
        auto param = [&](BoardFeet& f, int k) -> float& { return k < 2 ? f.slide[s][k] : f.rise[s]; };
        for (int it = 0; it < 8; it++) {
            BoardFeet w = FeetAt(at);
            float A[3], e[3];
            ankle(w, A);
            for (int k = 0; k < 3; k++) e[k] = target[k] - A[k];
            if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 0.03f * 0.03f) break;
            float J[3][3] = {};   // column k: the ankle's move for 1 cm of value k
            for (int k = 0; k < nv; k++) {
                BoardFeet p = w;
                param(p, k) += 1.f;
                float B[3];
                ankle(p, B);
                for (int c = 0; c < 3; c++) J[c][k] = B[c] - A[c];
            }
            float M[3][3] = {}, r[3] = {};   // normal equations, a little damped
            for (int i = 0; i < nv; i++) {
                for (int j = 0; j < nv; j++) for (int c = 0; c < 3; c++) M[i][j] += J[c][i] * J[c][j];
                M[i][i] += 1e-3f;
                for (int c = 0; c < 3; c++) r[i] += J[c][i] * e[c];
            }
            float x[3] = {0.f, 0.f, 0.f};
            for (int i = 0; i < nv; i++) {   // Gauss elimination (nv <= 3, M symmetric positive)
                for (int j = i + 1; j < nv; j++) {
                    const float m = M[j][i] / M[i][i];
                    for (int k = i; k < nv; k++) M[j][k] -= m * M[i][k];
                    r[j] -= m * r[i];
                }
            }
            for (int i = nv - 1; i >= 0; i--) {
                float v = r[i];
                for (int k = i + 1; k < nv; k++) v -= M[i][k] * x[k];
                x[i] = v / M[i][i];
            }
            for (int k = 0; k < nv; k++) {
                float& v = param(w, k);
                v = k < 2 ? std::clamp(v + x[k], -kFootSlideMax, kFootSlideMax) : std::clamp(v + x[k], kFootRiseMin, kFootRiseMax);
                v = Tenth(v);
            }
            StoreFeet(s, at, w);
        }
    };
    // the foot's orientation by its turn, heel / toe lift and roll, measured the same way (rotation vector of the miss)
    auto fitTurn = [&](int s, Quat want, float at) {
        const int ft = rig_.foot[s];
        auto footQ = [&](const BoardFeet& f) {
            std::vector<FTr> p;
            feetOverride_ = &f;
            ComponentPose(at, p, false);
            feetOverride_ = nullptr;
            return TrQ(p[ft]);
        };
        auto miss = [&](Quat q, float e[3]) {   // the turn from q to want, as a rotation vector (degrees)
            Quat d = QNorm(QMul(want, QInv(q)));
            if (d.w < 0.f) d = Quat{-d.x, -d.y, -d.z, -d.w};
            const float sn = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            const float k = sn > 1e-6f ? 2.f * std::atan2(sn, d.w) * 57.29578f / sn : 0.f;
            e[0] = d.x * k; e[1] = d.y * k; e[2] = d.z * k;
        };
        auto param = [&](BoardFeet& f, int k) -> float& { return k == 0 ? f.turn[s] : k == 1 ? f.lift[s] : f.roll[s]; };
        const float rollMax = FeetRiseMode() ? kFootRollFreeMax : kFootRollMax;
        const float lo[3] = {-kFootTurnMax, -kTipLiftMax, -rollMax}, hi[3] = {kFootTurnMax, kHeelLiftMax, rollMax};
        for (int it = 0; it < 8; it++) {
            BoardFeet w = FeetAt(at);
            float e[3];
            const Quat q0 = footQ(w);
            miss(q0, e);
            if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 0.25f) break;
            float J[3][3] = {};
            for (int k = 0; k < 3; k++) {
                BoardFeet p = w;
                param(p, k) += 1.f;
                float a[3], b[3];
                miss(q0, a);
                miss(footQ(p), b);
                for (int c = 0; c < 3; c++) J[c][k] = a[c] - b[c];   // how much nearer 1 degree of value k brings it
            }
            float M[3][3] = {}, r[3] = {}, x[3] = {};
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) for (int c = 0; c < 3; c++) M[i][j] += J[c][i] * J[c][j];
                M[i][i] += 1e-2f;
                for (int c = 0; c < 3; c++) r[i] += J[c][i] * e[c];
            }
            for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) {
                const float m = M[j][i] / M[i][i];
                for (int k = i; k < 3; k++) M[j][k] -= m * M[i][k];
                r[j] -= m * r[i];
            }
            for (int i = 2; i >= 0; i--) {
                float v = r[i];
                for (int k = i + 1; k < 3; k++) v -= M[i][k] * x[k];
                x[i] = v / M[i][i];
            }
            for (int k = 0; k < 3; k++) {
                float& v = param(w, k);
                v = std::round(std::clamp(v + std::clamp(x[k], -30.f, 30.f), lo[k], hi[k]));
            }
            StoreFeet(s, at, w);
        }
    };
    float turned = 0.f;   // the largest foot orientation miss, degrees
    auto fit = [&]() {
        float worst = 0.f;
        turned = 0.f;
        for (size_t i = 0; i < times.size(); i++) {
            const float at = times[i];
            for (int s = 0; s < 2; s++) {
                if (!side[s]) continue;
                const Want& w = want[s][i];
                BoardFeet f = FeetAt(at);
                f.placed[s] = true;   // attached even if every value comes out zero
                StoreFeet(s, at, f);
                BoardFootTurnTo(s, w.foot, at);   // a first guess (turn and lift)
                for (int pass = 0; pass < 3; pass++) {   // orientation, then the ankle, then the knee: again
                    fitTurn(s, w.foot, at);
                    fitAnkle(s, w.ankle, at);
                    BoardKneeToward(s, w.knee, at);
                }
                fitTurn(s, w.foot, at);
                fitAnkle(s, w.ankle, at);
                std::vector<FTr> got;
                ComponentPose(at, got, false);
                const FTr& F = got[rig_.foot[s]];
                const float dx = F.px - w.ankle[0], dy = F.py - w.ankle[1], dz = F.pz - w.ankle[2];
                worst = std::max(worst, std::sqrt(dx * dx + dy * dy + dz * dz));
                const float c = std::fabs(QDot(TrQ(F), w.foot));
                turned = std::max(turned, 2.f * std::acos(std::min(1.f, c)) * 57.29578f);
            }
        }
        return worst;
    };
    const float worst = fit();   // 2026-12-08: each foot is seated by itself (a foot the keys held off the deck stays off)
    if (worstCm) *worstCm = worst;
    if (worstDeg) *worstDeg = turned;
    return true;
}
