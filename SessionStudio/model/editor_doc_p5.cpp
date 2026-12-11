// Session Studio -- EditorDoc: hand IK and per-bone timeline rows.
#include "editor_doc.h"
#include "board_mesh.h"
#include "ik.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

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
}

// a held clip keeps one value for all the time; else the side's settings are keyed at t
BoardFeet EditorDoc::BlockedByBoard(int side, float t, const BoardFeet& f) const {
    if (!footCollide || !rig_.Ok() || !BoardFeetOn() || side < 0 || side > 1) return f;
    BoardPose b;
    if (!BoardAt(t, b)) return f;   // no board recorded: nothing to bump into
    float sw[2] = {-1.f, -1.f}, trust[2] = {1.f, 1.f};
    SeatWeightsAt(t, f, sw, trust);
    // the GAME's foot seats this one: it rests on the deck, a little under the surface here and there, and is stopped only
    // when it goes through (BoardSeatedPenetration). 2026-12-11 (review): such a foot was not collided at all
    const bool seated = sw[side] >= 0.5f;
    const BoardFeet old = FeetAt(t);
    // 2026-12-11: a heel up alone, where the deck can be touched: the mod's own rule keeps the toes out of it and bends
    // them on it (pelvis.cpp, LiftOnDeck). The collider's tip point does not bend with them and would stop the ring: it is
    // left out; the rest (heel, ball, edges, shin, trucks, wheels) still stops it
    float pts[kBoardSolidPoints][3] = {};   // the last pose's test points (shoe and shin)
    auto depth = [&](const BoardFeet& x) {
        std::vector<FTr> cs;
        feetOverride_ = &x;
        ComponentPose(t, cs, false);
        feetOverride_ = nullptr;
        if ((int)cs.size() != (int)skel_.names.size()) return 0.f;
        float radius[kBoardSolidPoints];
        BoardSolidPoints(cs.data(), rig_, side, pts, radius);
        if (seated) return BoardSeatedPenetration(cs.data(), rig_, side, b);
        return BoardPenetration(cs.data(), rig_, side, b, 0.f, ColliderTip(old, x, side, sw[side], trust[side]));
    };
    auto mix = [&](float u) {   // this side's values, u of the way from the stored ones to f
        BoardFeet x = f;
        auto l = [&](float a, float z) { return a + (z - a) * u; };
        x.knee[side] = l(old.knee[side], f.knee[side]);
        x.slide[side][0] = l(old.slide[side][0], f.slide[side][0]);
        x.slide[side][1] = l(old.slide[side][1], f.slide[side][1]);
        x.turn[side] = l(old.turn[side], f.turn[side]);
        x.lift[side] = l(old.lift[side], f.lift[side]);
        x.roll[side] = l(old.roll[side], f.roll[side]);
        x.rise[side] = l(old.rise[side], f.rise[side]);
        return x;
    };
    // a shoe already in it (an older clip) may move, never deeper; 3 mm for the deck's curves and the sole's points
    // 2026-12-10 (measured: 0.05 cm more at each step crept 0.8 cm into the board over a drag): never deeper than before
    const float allow = std::max(kBoardTouch, depth(old));
    float from[kBoardSolidPoints][3];
    std::memcpy(from, pts, sizeof from);
    const float d1 = depth(f);
    float far = 0.f;
    for (int i = 0; i < kBoardSolidPoints; i++) {
        const float x = pts[i][0] - from[i][0], y = pts[i][1] - from[i][1], z = pts[i][2] - from[i][2];
        far = std::max(far, std::sqrt(x * x + y * y + z * z));
    }
    // the first step on the way that goes in, steps of at most 0.75 cm of the fastest test point (the deck is 1.6 cm
    // thick): a quick drag, a ring or the knee slider never jumps through the board (2026-12-10, review: counted from the
    // ankle, which a turn or the knee hardly moves, 14 of 864 such jumps went through it)
    const int steps = std::clamp((int)std::ceil(far / 0.75f), 1, 120);
    float hi = -1.f;
    for (int i = 1; i <= steps; i++) if ((i == steps ? d1 : depth(mix((float)i / steps))) > allow) { hi = (float)i / steps; break; }
    if (hi < 0.f) return f;
    float lo = hi - 1.f / steps;
    for (int i = 0; i < 10; i++) { const float m = 0.5f * (lo + hi); (depth(mix(m)) > allow ? hi : lo) = m; }
    blockedByBoard_ = true;
    return mix(lo);
}

void EditorDoc::StoreFeet(int side, float t, const BoardFeet& fAsked) {
    const BoardFeet f = BlockedByBoard(side, t, fAsked);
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
    auto put = [&](float at, const BoardFeet& v, bool eased = true) {
        auto one = [&](std::vector<PosKey>& keys, float x, float y, float z, bool smooth) {
            for (auto& k : keys) if (std::fabs(k.t - at) < kKeyEps) { k.v[0] = x; k.v[1] = y; k.v[2] = z; return; }
            keys.push_back(PosKey{at, {x, y, z}, smooth});
            std::sort(keys.begin(), keys.end(), [](const PosKey& a, const PosKey& b) { return a.t < b.t; });
        };
        one(clip_.feetA[side], v.knee[side], v.slide[side][0], v.slide[side][1], eased);
        one(clip_.feetB[side], v.turn[side], v.lift[side], v.roll[side], eased);
        one(clip_.feetC[side], v.on[side] >= 0.5f ? 1.f : 0.f, v.rise[side], 0.f, false);
    };
    // the first key in the middle: the start keeps what it had (as for the bones)
    // 2026-12-10 (owner: a foot moved between the flip and the landing changed the legs elsewhere too): a foot's first
    // key also keys the instants around it (FeetSeedTimes), holding what the foot had there (the game's foot, unless set)
    // 2026-12-11 (owner): these automatic keys are Smooth, as the moved one
    bool seeded = false;
    if (clip_.feetA[side].empty() && autoStartKey) {
        const std::vector<float> seeds = seedFeet_ ? FeetSeedTimes() : std::vector<float>{0.f};
        for (float st : seeds)
            if (std::fabs(st - t) >= kKeyEps && st <= clip_.duration + kKeyEps) put(st, c);
        seeded = true;
    }
    put(t, f);
    // ...but a stretch between two automatic keys, where the foot only stays put, is Linear: the spline would swing it
    // the wrong way there (measured 0.5 to 0.9 cm before the flip for an 8 cm move)
    if (seeded)
        for (size_t i = 0; i + 1 < clip_.feetA[side].size(); i++) {
            PosKey &a = clip_.feetA[side][i], &b = clip_.feetB[side][i];
            if (std::fabs(a.t - t) >= kKeyEps && std::fabs(clip_.feetA[side][i + 1].t - t) >= kKeyEps) a.smooth = b.smooth = false;
        }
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

// a foot the automatic seating leaves free here (a trick before its landing, a foot the game lifts): dragged the
// player's way, slide and rise together (BoardSlideTo)
bool EditorDoc::BoardFootFree(int side, float t) const {
    if (!BoardFeetOn() || side < 0 || side > 1 || !rig_.Ok()) return false;
    const BoardFeet w = FeetAt(t);
    BoardPose deck;
    if (!w.autoSeat || !DeckFor(t, deck)) return false;
    BoardFeet probe = w;
    if (!probe.Side(side)) probe.slide[side][0] = 1e-3f;
    float sw[2] = {-1.f, -1.f};
    SeatWeightsAt(t, probe, sw);
    return sw[side] >= 0.f && sw[side] < 0.5f;
}

// ------------------------------------------------------------------ 2026-12-10: a foot put on the deck's top by the user
EditorDoc::FootContact EditorDoc::BoardFootContact(int side, float t) const {
    if (!BoardFeetOn() || side < 0 || side > 1 || !rig_.Ok()) return FootContact::None;
    BoardPose b;
    if (!BoardAt(t, b)) return FootContact::None;
    const BoardFeet w = FeetAt(t);
    std::vector<FTr> cs;
    ComponentPose(t, cs, false);   // the pose as edited and shown
    if ((int)cs.size() != BoneCount()) return FootContact::None;
    const SoleTop top = SoleOverDeckTop(cs.data(), rig_, side, b);
    BoardPose deck;
    if (w.autoSeat && DeckFor(t, deck)) {   // the game's sole seats it here: the mod lays it on the deck (BoardFootFree)
        BoardFeet probe = w;
        if (!probe.Side(side)) probe.slide[side][0] = 1e-3f;
        float sw[2] = {-1.f, -1.f};
        SeatWeightsAt(t, probe, sw);
        // 2026-12-11 (owner, Manual_RGS_regular: a foot slid 24 cm off the side, still called seated): and the sole as
        // edited is still there: two of its points over the deck's outline, the lowest not hanging well over it
        if (sw[side] >= 0.5f && top.inside >= 2 && top.gap < kSeatFull) return FootContact::Seated;
    }
    if (SoleOnDeckTop(top)) return FootContact::OnTop;
    if (BoardPenetration(cs.data(), rig_, side, b, 0.5f) > 0.f) return FootContact::Touching;
    return FootContact::Free;
}

bool EditorDoc::RiseOntoTop(int side, float t, const BoardFeet& w, float lo, float hi, float& rise, float* gapOut) const {
    BoardPose b;
    if (!rig_.Ok() || !BoardAt(t, b) || !(lo < hi)) return false;
    rise = w.rise[side];
    auto top = [&](float r) {
        BoardFeet x = w;
        x.rise[side] = r;
        std::vector<FTr> cs;
        ComponentPoseWithFeet(t, x, cs);
        return (int)cs.size() == BoneCount() ? SoleOverDeckTop(cs.data(), rig_, side, b) : SoleTop{};
    };
    // walked from w's rise toward the surface in 1 cm steps (far down the leg's reach shortens the rise: the gap is not
    // monotonic there, measured on Treflip_9), then halved between the two steps around it
    // Going down, the gap may stop shrinking before the surface (measured on KickFlip_8 and Treflip_9): over the deck the
    // mod never lowers a foot the game holds off it under the game's own sole (pelvis.cpp, ApplyBoardFeet: rise >= -gap),
    // and the leg's reach stops it too. The rise is then the highest one at that floor, and the result says whether that
    // floor is on the deck's top (SoleOnDeckTop); gapOut: the gap there
    const float from = std::clamp(w.rise[side], lo, hi);
    float a = from, ga = top(a).gap, prev = std::min(hi, from + 20.f);
    if (gapOut) *gapOut = ga;
    if (ga > 1e8f) return false;   // not over the deck
    const float dir = ga > 0.f ? -1.f : 1.f, end = dir < 0.f ? lo : hi;
    for (int i = 0; i < 200 && a != end; i++) {
        float b = a + dir;
        if ((b - end) * dir > 0.f) b = end;
        const float gb = top(b).gap;
        if (gb > 1e8f) return false;   // left the deck on the way
        if ((ga > 0.f) != (gb > 0.f)) {
            float over = ga > 0.f ? a : b, under = ga > 0.f ? b : a;
            for (int k = 0; k < 16; k++) {
                const float m = 0.5f * (over + under);
                (top(m).gap > 0.f ? over : under) = m;
            }
            rise = over;
            if (gapOut) *gapOut = top(over).gap;
            return SoleOnDeckTop(top(over));
        }
        if (dir < 0.f && gb >= ga - 0.01f) {   // going down, no lower any more: the floor
            if (gb > ga + 0.01f) rise = a;   // higher again (a sole point left the outline): the lowest seen
            else {   // the highest rise at the floor (between the last step still going down and a)
                float upper = prev, lower = a;
                for (int k = 0; k < 16; k++) {
                    const float m = 0.5f * (upper + lower);
                    (top(m).gap > ga + 0.02f ? upper : lower) = m;
                }
                rise = upper;
            }
            const SoleTop at = top(rise);
            if (gapOut) *gapOut = at.gap;
            return SoleOnDeckTop(at);
        }
        prev = a;
        a = b;
        ga = gb;
    }
    return false;
}

bool EditorDoc::KeepOnTop(int side, float t, BoardFeet& w) {
    if (side < 0 || side > 1 || !holdTop_[side]) return false;
    float r;
    const bool ok = RiseOntoTop(side, t, w, kFootRiseMin, kFootRiseMax, r);
    if (!ok) { holdTop_[side] = false; topLeft_ = true; return false; }   // off the deck's top: free from here on
    w.rise[side] = std::min(kFootRiseMax, std::ceil(r * 10.f) / 10.f);   // a tenth up: never into the deck
    return true;
}

// 2026-12-10 (owner: "Put on the board must lay the sole flat on the deck"): the foot's turn, roll and heel / toes are
// solved (Studio's own preview, the mod's math) so the sole is parallel to the deck's surface where it stands, the toes
// pointing where they did as nearly as that allows; then the foot is lowered onto it. Only these values and the rise
// change, so the rest of the body does not move. The clip stores nothing new
bool EditorDoc::BoardFootSetDown(int side, float t, const char** why) {
    auto no = [&](const char* m) { if (why) *why = m; return false; };
    if (why) *why = nullptr;
    if (!BoardFeetOn() || side < 0 || side > 1 || !rig_.Ok()) return no("this clip has no feet on the board");
    BoardPose b;
    if (!BoardAt(t, b)) return no("no board is recorded at this instant");
    std::vector<FTr> cs, game;
    ComponentPose(t, cs, false);
    const bool noFeet = noFeet_;
    noFeet_ = true;
    ComponentPose(t, game, false);
    noFeet_ = noFeet;
    if ((int)cs.size() != BoneCount() || (int)game.size() != BoneCount()) return no("no pose here");
    const SoleTop start = SoleOverDeckTop(cs.data(), rig_, side, b);
    if (start.inside < 2) return no("the foot is not over the deck: bring it over the board first");
    auto dot = [](const float a[3], const float c[3]) { return a[0] * c[0] + a[1] * c[1] + a[2] * c[2]; };
    auto cross = [](const float a[3], const float c[3], float o[3]) {
        o[0] = a[1] * c[2] - a[2] * c[1]; o[1] = a[2] * c[0] - a[0] * c[2]; o[2] = a[0] * c[1] - a[1] * c[0];
    };
    auto soleOf = [&](const std::vector<FTr>& p, float n[3], float f[3]) {   // the sole's normal and the shoe's length
        Quat ring;
        float sign;
        if (!FootRingFrame(p.data(), game.data(), rig_, side, ring, sign)) return false;
        n[0] = 1.f; n[1] = n[2] = 0.f; f[0] = f[1] = 0.f; f[2] = 1.f;
        QRotVec(ring, n[0], n[1], n[2]);
        QRotVec(ring, f[0], f[1], f[2]);
        return true;
    };
    float n0[3], f0[3];
    if (!soleOf(cs, n0, f0)) return no("this skeleton has no toe bone to find the sole with");
    float deckUp[3] = {0.f, 0.f, 1.f}, deckX[3] = {1.f, 0.f, 0.f};
    QRotVec(b.q, deckUp[0], deckUp[1], deckUp[2]);
    QRotVec(b.q, deckX[0], deckX[1], deckX[2]);
    if (dot(n0, deckUp) < 0.f) return no("the sole faces away from the deck's top: turn the foot (rings) first");
    // the deck's surface where the middle of the sole is (it bends up at the tail and the nose), and the toes' heading
    // on it. Taken again from the pose found: turning and lowering the foot moves its sole along a curved end
    float nT[3], fT[3];
    auto aim = [&](const std::vector<FTr>& pose) {
        float pts[kBoardSolidPoints][3], rad[kBoardSolidPoints];
        BoardSolidPoints(pose.data(), rig_, side, pts, rad);
        float mid[3];
        for (int k = 0; k < 3; k++) mid[k] = 0.5f * (pts[0][k] + pts[2][k]) - b.p[k];
        const float slope = DeckKickSlope(dot(mid, deckX));
        for (int k = 0; k < 3; k++) nT[k] = (deckUp[k] - slope * deckX[k]) / std::sqrt(1.f + slope * slope);
        for (int k = 0; k < 3; k++) fT[k] = f0[k] - dot(f0, nT) * nT[k];
        const float l = std::sqrt(dot(fT, fT));
        if (l < 0.2f) return false;
        for (float& v : fT) v /= l;
        return true;
    };
    if (!aim(cs)) return no("the toes point straight into the deck: turn the foot (rings) first");
    const float depth0 = BoardPenetration(cs.data(), rig_, side, b);

    // from here on only trial poses: they all use the seat weights of a PLACED foot at t (SeatWeightsAt keeps them)
    const BoardFeet w0 = FeetAt(t);
    BoardFeet probe = w0;
    if (!probe.Side(side)) probe.slide[side][0] = 1e-3f;
    float seat[2] = {-1.f, -1.f};
    SeatWeightsAt(t, probe, seat);
    const float rollMax = seat[side] >= 0.5f ? kFootRollMax : kFootRollFreeMax;
    const float lo[3] = {-kFootTurnMax, -rollMax, -kTipLiftMax}, hi[3] = {kFootTurnMax, rollMax, kHeelLiftMax};   // turn, roll, lift
    std::vector<FTr> p;
    // what is left: the sole's tilt (3, radians) and, weighing a fifth, the toes' heading: flat comes first
    auto miss = [&](const float v[3], float e[4]) {
        BoardFeet x = probe;
        x.turn[side] = v[0]; x.roll[side] = v[1]; x.lift[side] = v[2];
        ComponentPoseWithFeet(t, x, p);
        float n[3], f[3], c[3];
        if (!soleOf(p, n, f)) { e[0] = e[1] = e[2] = e[3] = 10.f; return 400.f; }
        cross(n, nT, c);
        const float l = std::sqrt(dot(c, c)), ang = std::atan2(l, dot(n, nT));
        for (int k = 0; k < 3; k++) e[k] = l > 1e-6f ? c[k] / l * ang : 0.f;
        float fp[3];
        for (int k = 0; k < 3; k++) fp[k] = f[k] - dot(f, nT) * nT[k];
        cross(fp, fT, c);
        e[3] = 0.2f * std::atan2(dot(c, nT), dot(fp, fT));
        return e[0] * e[0] + e[1] * e[1] + e[2] * e[2] + e[3] * e[3];
    };
    const float starts[3][3] = {{w0.turn[side], w0.roll[side], w0.lift[side]}, {w0.turn[side], 0.f, 0.f}, {0.f, 0.f, 0.f}};
    BoardFeet w = w0;
    float best[3] = {w0.turn[side], w0.roll[side], w0.lift[side]}, gap = 1e9f;
    for (int pass = 0; pass < 4; pass++) {
    float bestCost = 1e9f;
    for (const auto& from : starts) {
        float v[3], e[4], damp = 1e-6f;
        for (int k = 0; k < 3; k++) v[k] = std::clamp(from[k], lo[k], hi[k]);
        float cost = miss(v, e);
        for (int it = 0; it < 30 && cost > 1e-7f && damp < 1.f; it++) {
            float J[4][3];
            for (int k = 0; k < 3; k++) {
                const float h = v[k] + 1.f > hi[k] ? -1.f : 1.f;
                float u[3] = {v[0], v[1], v[2]}, eh[4];
                u[k] += h;
                miss(u, eh);
                for (int c = 0; c < 4; c++) J[c][k] = (eh[c] - e[c]) / h;
            }
            float M[3][3] = {}, r[3] = {}, x[3] = {};
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) for (int c = 0; c < 4; c++) M[i][j] += J[c][i] * J[c][j];
                M[i][i] += damp;
                for (int c = 0; c < 4; c++) r[i] -= J[c][i] * e[c];
            }
            for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) {
                const float m = M[j][i] / M[i][i];
                for (int k = i; k < 3; k++) M[j][k] -= m * M[i][k];
                r[j] -= m * r[i];
            }
            for (int i = 2; i >= 0; i--) {
                float s = r[i];
                for (int k = i + 1; k < 3; k++) s -= M[i][k] * x[k];
                x[i] = s / M[i][i];
            }
            float u[3], eu[4];
            for (int k = 0; k < 3; k++) u[k] = std::clamp(v[k] + std::clamp(x[k], -30.f, 30.f), lo[k], hi[k]);
            const float cu = miss(u, eu);
            if (cu < cost) {
                for (int k = 0; k < 3; k++) v[k] = u[k];
                for (int c = 0; c < 4; c++) e[c] = eu[c];
                cost = cu;
                damp = std::max(1e-8f, damp * 0.3f);
            } else damp *= 10.f;
        }
        if (cost < bestCost - 1e-6f) { bestCost = cost; for (int k = 0; k < 3; k++) best[k] = v[k]; }
    }
    w = w0;
    w.turn[side] = Tenth(best[0]); w.roll[side] = Tenth(best[1]); w.lift[side] = Tenth(best[2]);
    if (!w.Side(side)) w.slide[side][0] = 0.1f;   // placed even with every value at zero: an unplaced foot is the game's
    float rise = w.rise[side];
    gap = 1e9f;
    RiseOntoTop(side, t, w, kFootRiseMin, kFootRiseMax, rise, &gap);
    if (!(gap < 1e8f)) return no("laid flat, the sole would be off the deck: bring the foot further over the board");
    w.rise[side] = std::min(kFootRiseMax, std::ceil(rise * 10.f) / 10.f);
    ComponentPoseWithFeet(t, w, p);
    const float was[3] = {nT[0], nT[1], nT[2]};
    if (!aim(p) || dot(was, nT) > 0.99996f) break;   // under half a degree: the surface under the sole is the one aimed at
    }
    if (BoardPenetration(p.data(), rig_, side, b) > std::max(0.3f, depth0)) return no("laid flat here, the shoe or shin would go into the board: move the foot first");
    // never farther over the deck than it was: laid flat, a shoe turns about its ankle, and the mod may not let it come
    // down again (a free foot over the deck stays over the game's own sole). Then nothing is changed
    const float end = SoleOverDeckTop(p.data(), rig_, side, b).gap, higher = end - std::max(start.gap, 0.f);
    if (end >= kSoleTopTouch && higher > 0.05f) {
        char text[240];
        snprintf(text, sizeof text, "nothing changed: laid flat, this foot would end %.1f cm higher over the deck than now (the mod does not let it come down there; before the landing a free foot stays over the game's own sole)", higher);
        setDownWhy_ = text;
        if (why) *why = setDownWhy_.c_str();
        return false;
    }
    {
        const bool collide = footCollide;   // the final pose is checked above; the way to it is not a drag
        footCollide = false;
        StoreFeet(side, t, w);
        footCollide = collide;
    }
    ComponentPose(t, p, false);
    float n1[3], f1[3];
    const float tilt = soleOf(p, n1, f1) ? std::acos(std::clamp(dot(n1, nT), -1.f, 1.f)) * 57.29578f : 0.f;
    const float over = SoleOverDeckTop(p.data(), rig_, side, b).gap;
    char msg[240] = "";
    if (over < 1e8f && over >= kSoleTopTouch)
        snprintf(msg, sizeof msg, "lowered as far as it goes: %.1f cm over the deck's top, %.0f deg from flat (the mod stops a lowered foot at the game's own sole over the deck, or the leg's reach)", over, tilt);
    else if (tilt > 2.f)
        snprintf(msg, sizeof msg, "as flat as this foot's values allow: %.0f deg from the deck (limits of turn, heel / toes and roll)", tilt);
    else {
        const FootContact now = BoardFootContact(side, t);
        if (now != FootContact::OnTop && now != FootContact::Seated) snprintf(msg, sizeof msg, "the sole is flat, at the deck's edge: check it");
    }
    if (msg[0]) { setDownWhy_ = msg; if (why) *why = setDownWhy_.c_str(); }
    return true;   // something was stored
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
        // 2026-12-10 (review): was 0.2. A foot rolled 80-90 deg has the deck's up almost in its sole's plane (0.11-0.2
        // measured) and fell to the plane slide below, which moved it as far aside as up. Solved here it goes up, and the
        // stop below holds it if it would leave the line
        if (std::fabs(D) > 0.05f) {   // the deck's up well off the sole's plane
            float x[3] = {det3(v, b, u) / D, det3(a, v, u) / D, det3(a, b, v) / D};
            // 2026-12-10 (same report: pulled on Y, the left foot of KickFlip_6 also went 26 cm up over 40 cm): the slide
            // and rise are not laid out exactly along those axes (the turn, the deck's kick, the leg), and as the arrow
            // starts again from the foot as shown at each frame, a miss of 0.3-0.5 cm a frame added up. The miss is
            // measured on the foot as placed and taken off again (up to 4 passes, each kept only if it gets nearer)
            // (only within the limits: past one, the passes would make up for it with the other values, off the line)
            const int fb = rig_.foot[side];
            auto ankleOf = [&](const float y[3], float o[3]) {
                BoardFeet trial = w;
                trial.slide[side][0] = y[0];
                trial.slide[side][1] = y[1];
                trial.rise[side] = y[2];
                std::vector<FTr> now;
                feetOverride_ = &trial;
                ComponentPose(t, now, false);
                feetOverride_ = nullptr;
                if ((int)now.size() <= fb) return false;
                for (int k = 0; k < 3; k++) o[k] = (&now[fb].px)[k];
                return true;
            };
            if (x[0] >= -kFootSlideMax && x[0] <= kFootSlideMax && x[1] >= -kFootSlideMax && x[1] <= kFootSlideMax && x[2] >= kFootRiseMin && x[2] <= kFootRiseMax) {
                float A[3];
                if (ankleOf(x, A)) {
                    auto missOf = [&](const float p[3], float e[3]) { for (int k = 0; k < 3; k++) e[k] = target[k] - p[k]; return std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); };
                    float e[3];
                    float err = missOf(A, e);
                    for (int it = 0; it < 4 && err > 0.02f; it++) {
                        const float y[3] = {x[0] + det3(e, b, u) / D, x[1] + det3(a, e, u) / D, x[2] + det3(a, b, e) / D};
                        float A2[3], e2[3];
                        if (!ankleOf(y, A2)) break;
                        const float err2 = missOf(A2, e2);
                        if (err2 >= err - 1e-3f) break;
                        for (int k = 0; k < 3; k++) { x[k] = y[k]; e[k] = e2[k]; }
                        err = err2;
                    }
                }
            }
            const float s0 = x[0], s1 = x[1], r = x[2];
            // 2026-12-10 (owner: "I pull on Y, the foot stops, then slides off another way if I keep pulling"): each value
            // was held at its own limit, so once the rise reached +40 (or a slide 80) the other two took the rest of the
            // pull and the foot left the arrow's line (measured: up to 85 cm off it). The three values now stop together,
            // at the point of the line where the first one reaches its limit
            const float cur[3] = {w.slide[side][0], w.slide[side][1], w.rise[side]};
            const float want[3] = {s0, s1, r};
            const float lo[3] = {-kFootSlideMax, -kFootSlideMax, kFootRiseMin}, hi[3] = {kFootSlideMax, kFootSlideMax, kFootRiseMax};
            float share = 1.f;
            for (int k = 0; k < 3; k++) {
                const float d = want[k] - cur[k];
                const float room = d > 0.f ? hi[k] - cur[k] : lo[k] - cur[k];   // from the value as stored
                if (want[k] > hi[k] || want[k] < lo[k]) share = std::min(share, std::fabs(d) > 1e-6f ? std::max(0.f, room / d) : 0.f);
            }
            w.slide[side][0] = Tenth(std::clamp(cur[0] + (want[0] - cur[0]) * share, -kFootSlideMax, kFootSlideMax));
            w.slide[side][1] = Tenth(std::clamp(cur[1] + (want[1] - cur[1]) * share, -kFootSlideMax, kFootSlideMax));
            w.rise[side] = Tenth(std::clamp(cur[2] + (want[2] - cur[2]) * share, kFootRiseMin, kFootRiseMax));
            if (share < 1.f) footAtLimit_ = true;
            // 2026-12-10 (same report, KickFlip_6 left foot at 0.45 s pulled on X): once the leg is straight the mod shortens
            // the rise first, then the slide, so the foot went on along the leg's reach, 50 cm off the arrow's line. The
            // foot stops where it leaves the line: its move aside may be 0.05 cm plus a fifth of its move along the pull (a
            // fixed 0.5 cm still crept 10 cm along the leg's reach over a long pull, 0.5 cm a frame)
            {
                float A0[3], Af[3];
                const float d[3] = {want[0] - cur[0], want[1] - cur[1], want[2] - cur[2]};
                auto at = [&](float sh, float o[3]) { const float y[3] = {cur[0] + d[0] * sh, cur[1] + d[1] * sh, cur[2] + d[2] * sh}; return ankleOf(y, o); };
                auto off = [&](const float p[3]) {   // true when the foot left the pull's line
                    float dir[3] = {target[0] - A0[0], target[1] - A0[1], target[2] - A0[2]};
                    const float L = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                    if (L < 1e-4f) return false;
                    for (float& c : dir) c /= L;
                    const float m[3] = {p[0] - A0[0], p[1] - A0[1], p[2] - A0[2]};
                    const float along = m[0] * dir[0] + m[1] * dir[1] + m[2] * dir[2];
                    const float ax = m[0] - along * dir[0], ay = m[1] - along * dir[1], az = m[2] - along * dir[2];
                    return std::sqrt(ax * ax + ay * ay + az * az) > 0.05f + 0.2f * std::max(0.f, along);
                };
                if (ankleOf(cur, A0) && at(share, Af) && off(Af)) {
                    float a0 = 0.f, a1 = share;
                    for (int i = 0; i < 10; i++) { const float m = 0.5f * (a0 + a1); float p[3]; (at(m, p) && !off(p) ? a0 : a1) = m; }
                    share = a0;
                    w.slide[side][0] = Tenth(std::clamp(cur[0] + d[0] * share, -kFootSlideMax, kFootSlideMax));
                    w.slide[side][1] = Tenth(std::clamp(cur[1] + d[1] * share, -kFootSlideMax, kFootSlideMax));
                    w.rise[side] = Tenth(std::clamp(cur[2] + d[2] * share, kFootRiseMin, kFootRiseMax));
                    footAtLimit_ = true;
                }
            }
            KeepOnTop(side, t, w);   // 2026-12-10: a gesture begun on the deck's top slides on it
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
        // 2026-12-10 (owner: pulled on, the foot stopped, then slid off another way): a slide held at its limit (80 cm)
        // left the rest of the pull to the other one (measured: 27 cm off the arrow's line). The foot stops there whole
        for (int k = 0; k < 2; k++) {
            const float c = w.slide[side][k];
            if (std::fabs(sl[k]) >= kFootSlideMax - 1e-3f && (sl[k] - c) * sl[k] >= 0.f && std::fabs(sl[1 - k] - w.slide[side][1 - k]) > 1e-3f) {
                sl[0] = w.slide[side][0];
                sl[1] = w.slide[side][1];
                footAtLimit_ = true;
                break;
            }
        }
    }
    w.slide[side][0] = Tenth(sl[0]);
    w.slide[side][1] = Tenth(sl[1]);
    if (!dk) KeepOnTop(side, t, w);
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

std::vector<float> EditorDoc::SeedTimes() const {
    std::vector<float> times{0.f};
    if (!HasFigure() || !IsTrickClip()) return times;
    for (int ph : {2, 4}) {   // flip, landing
        const float pt = PhaseStart(ph);
        if (pt <= 0.f || pt > clip_.duration) continue;
        bool near = false;
        for (float t : times) if (std::fabs(t - pt) < 1.5f / 30.f) near = true;
        if (!near) times.push_back(pt);
    }
    return times;
}

// 2026-12-11 (owner): a foot's automatic keys in a trick: the start, the flip and the last instant (the junction with its
// landing clip, as LinkStartToTrick reads it). None at the landing marker: nothing holds the legs in the landing phase
std::vector<float> EditorDoc::FeetSeedTimes() const {
    std::vector<float> times{0.f};
    if (!HasFigure() || !IsTrickClip()) return times;
    const TrickMarkers& m = clip_.markers;
    const float ground = m.ok ? m.ground : clip_.duration;
    const float end = std::min(ground > 0.f ? ground : clip_.duration, clip_.duration);
    const float flip = PhaseStart(2), near = 1.5f / 30.f;
    if (flip >= near && flip <= end - near) times.push_back(flip);
    if (end > 0.f) times.push_back(end);
    return times;
}

int EditorDoc::SeedKeys() {
    LockGuard lockGuard{*this};   // 2026-11-26: locked start and end, after the change
    if (!HasFigure() || !clip_.tracks.empty() || !IsTrickClip() || !HasSkeleton()) return 0;
    const std::vector<float> times = SeedTimes();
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
// ------------------------------------------------------------------ step 3b: attached / free
bool EditorDoc::BoardLeg(int bone) const { return BoardFeetOn() && LegSide(bone) >= 0; }   // 2026-12-10: no free foot any more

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

bool FootRingFrame(const FTr* cs, const FTr* game, const PelvisRig& r, int side, Quat& ring, float& turnSign) {
    if (!cs || !game || !r.Ok() || side < 0 || side > 1 || r.toe[side] < 0) return false;
    const FTr &F = cs[r.foot[side]], &T = cs[r.toe[side]], &Fg = game[r.foot[side]], &Kg = game[r.calf[side]];
    float x[3] = {1.f, 0.f, 0.f};
    QRotVec(Quat{Fg.qx, Fg.qy, Fg.qz, Fg.qw}, x[0], x[1], x[2]);
    turnSign = x[0] * (Kg.px - Fg.px) + x[1] * (Kg.py - Fg.py) + x[2] * (Kg.pz - Fg.pz) < 0.f ? -1.f : 1.f;
    float n[3] = {1.f, 0.f, 0.f};
    QRotVec(Quat{F.qx, F.qy, F.qz, F.qw}, n[0], n[1], n[2]);
    for (float& v : n) v *= turnSign;
    float f[3] = {T.px - F.px, T.py - F.py, T.pz - F.pz};
    const float d = f[0] * n[0] + f[1] * n[1] + f[2] * n[2];
    for (int k = 0; k < 3; k++) f[k] -= d * n[k];
    const float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (l < 1.f) return false;
    for (float& v : f) v /= l;
    const float ex[3] = {1.f, 0.f, 0.f};
    const Quat toN = ShortestArc(ex, n);   // X on the normal, then about it until Z lies along the shoe
    float z[3] = {0.f, 0.f, 1.f};
    QRotVec(toN, z[0], z[1], z[2]);
    const float s = n[0] * (z[1] * f[2] - z[2] * f[1]) + n[1] * (z[2] * f[0] - z[0] * f[2]) + n[2] * (z[0] * f[1] - z[1] * f[0]);
    const float c = z[0] * f[0] + z[1] * f[1] + z[2] * f[2];
    ring = QNorm(QMul(AxisAngleDeg(n, std::atan2(s, c) * 57.29578f), toN));
    return true;
}

bool EditorDoc::BoardFootRingFrame(int side, float t, Quat& ring, float& turnSign) const {
    if (!BoardFeetOn() || side < 0 || side > 1 || !rig_.Ok()) return false;
    std::vector<FTr> cs, game;
    ComponentPose(t, cs, false);
    const bool before = noFeet_;
    noFeet_ = true;
    ComponentPose(t, game, false);
    noFeet_ = before;
    if ((int)cs.size() != BoneCount() || (int)game.size() != BoneCount()) return false;
    return FootRingFrame(cs.data(), game.data(), rig_, side, ring, turnSign);
}

void EditorDoc::BoardFootRollBy(int side, float deg, float t) {
    if (!BoardFeetOn() || side < 0 || side > 1 || !std::isfinite(deg)) return;
    BoardFeet w = FeetAt(t);
    const float rollMax = FeetRiseMode() ? kFootRollFreeMax : kFootRollMax;   // 2026-12-08: not seated, further
    w.roll[side] = std::clamp(w.roll[side] + deg, -rollMax, rollMax);
    StoreFeet(side, t, w);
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
    struct NoCollide {   // 2026-12-10: the conversion fits the old keyed pose as it was (the board does not block it)
        bool& b; bool was;
        explicit NoCollide(bool& x) : b(x), was(x) { b = false; }
        ~NoCollide() { b = was; }
    } noCollide(footCollide), noSeed(seedFeet_);   // nor the automatic keys (the old keys are fitted as they were)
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
