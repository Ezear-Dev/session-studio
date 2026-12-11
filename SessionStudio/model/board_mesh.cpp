// Session Studio -- the skateboard of the 3D view (PLAN-MANNEQUIN stage 2), see board_mesh.h
#include "board_mesh.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
constexpr float kPi = 3.14159265358979f;
struct V { float x = 0, y = 0, z = 0; };
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V Cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Len(V a) { return std::sqrt(Dot(a, a)); }
bool Unit(V a, V& out) {
    const float l = Len(a);
    if (!(l > 1e-6f) || !std::isfinite(l)) return false;
    out = a * (1.f / l);
    return true;
}
V Rot(const Quat& q, V v) { QRotVec(q, v.x, v.y, v.z); return v; }

struct Out {
    Mesh& m;
    int bone;
    uint32_t Vert(V p, V n, uint32_t c) {
        V u;
        if (!Unit(n, u)) u = {0, 0, 1};
        m.verts.push_back(MeshVertex{{p.x, p.y, p.z}, {u.x, u.y, u.z}, c});
        return (uint32_t)m.verts.size() - 1;
    }
    void Tri(uint32_t a, uint32_t b, uint32_t c) {
        m.idx.push_back(a); m.idx.push_back(b); m.idx.push_back(c);
        m.triBone.push_back((int16_t)bone);
    }
    void Quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { Tri(a, b, c); Tri(a, c, d); }
    void Ellipsoid(V c, V ax, V ay, V az, float rx, float ry, float rz, uint32_t col, int lat = 8, int lon = 16) {
        const uint32_t base = (uint32_t)m.verts.size();
        for (int i = 0; i <= lat; i++) {
            const float th = kPi * (float)i / (float)lat, st = std::sin(th), ct = std::cos(th);
            for (int j = 0; j < lon; j++) {
                const float ph = 2.f * kPi * (float)j / (float)lon, x = st * std::cos(ph), y = st * std::sin(ph);
                Vert(c + ax * (x * rx) + ay * (y * ry) + az * (ct * rz), ax * (x / rx) + ay * (y / ry) + az * (ct / rz), col);
            }
        }
        for (int i = 0; i < lat; i++)
            for (int j = 0; j < lon; j++) {
                const uint32_t a0 = base + i * lon + j, a1 = base + i * lon + (j + 1) % lon, b0 = a0 + lon, b1 = a1 + lon;
                if (i > 0) Tri(a0, b0, a1);
                if (i + 1 < lat) Tri(a1, b0, b1);
            }
    }
    void Tube(V a, V b, float r, uint32_t col, int segs = 10) {
        V d;
        if (!Unit(b - a, d)) return;
        V e1;
        const V h = std::fabs(d.z) < 0.9f ? V{0, 0, 1} : V{1, 0, 0};
        if (!Unit(h - d * Dot(h, d), e1)) return;
        const V e2 = Cross(d, e1);
        const uint32_t base = (uint32_t)m.verts.size();
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < segs; i++) {
                const float t = 2.f * kPi * (float)i / (float)segs;
                const V n = e1 * std::cos(t) + e2 * std::sin(t);
                Vert((k ? b : a) + n * r, n, col);
            }
        for (int i = 0; i < segs; i++) {
            const uint32_t a0 = base + i, a1 = base + (i + 1) % segs;
            Quad(a0, a0 + segs, a1 + segs, a1);
        }
    }
};

bool Fin(const FTr& t) {
    return std::isfinite(t.px) && std::isfinite(t.py) && std::isfinite(t.pz) && std::isfinite(t.qx) && std::isfinite(t.qy) &&
           std::isfinite(t.qz) && std::isfinite(t.qw) && std::fabs(t.px) < 1e5f && std::fabs(t.py) < 1e5f && std::fabs(t.pz) < 1e5f;
}
float Kick(float x) { return DeckKick(x); }             // nose and tail rise past the trucks (board.h, shared with the feet)
float KickSlope(float x) { return DeckKickSlope(x); }
float HalfWidth(float x) {
    const float ax = std::fabs(x), flat = kDeckHalfLength - kDeckHalfWidth;
    if (ax <= flat) return kDeckHalfWidth;
    const float d = ax - flat;
    return std::sqrt(std::max(0.f, kDeckHalfWidth * kDeckHalfWidth - d * d));
}
float HalfWidthSlope(float x) {   // d(HalfWidth)/dx
    const float ax = std::fabs(x), flat = kDeckHalfLength - kDeckHalfWidth;
    if (ax <= flat) return 0.f;
    const float d = ax - flat, w = std::max(0.3f, HalfWidth(x));
    return (x < 0.f ? 1.f : -1.f) * d / w;
}
} // namespace

BoardRig BuildBoardRig(const SkeletonFile& s) {
    BoardRig r;
    auto f = [&](const char* n) {
        const std::string full = std::string("SKXX_SkateSkel_") + n;
        for (size_t i = 0; i < s.names.size(); i++) if (s.names[i] == full) return (int)i;
        return -1;
    };
    r.root = f("Root"); r.deck = f("Flipper");
    r.truck[0] = f("Truck_Front"); r.truck[1] = f("Truck_Back");
    r.wheel[0] = f("Wheel_FL"); r.wheel[1] = f("Wheel_FR"); r.wheel[2] = f("Wheel_BL"); r.wheel[3] = f("Wheel_BR");
    r.ok = r.deck >= 0;
    return r;
}

bool BuildRealBoardMesh(const BoardPose& board, int deckBone, Mesh& out) {
    const int deck = deckBone > 0 ? deckBone : 0;
    std::vector<FTr> cs((size_t)deck + 1, FTr{0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0});
    const Quat q = QNorm(board.q);
    const V up = Rot(q, V{0, 0, 1});
    FTr& d = cs[(size_t)deck];
    d.qx = q.x; d.qy = q.y; d.qz = q.z; d.qw = q.w;
    d.px = board.p[0] - up.x * kFlipperAboveDeckBone;
    d.py = board.p[1] - up.y * kFlipperAboveDeckBone;
    d.pz = board.p[2] - up.z * kFlipperAboveDeckBone;
    BoardRig rigid;   // no truck or wheel bones: the rigid layout, whatever the skeleton's board does
    rigid.deck = deck;
    rigid.ok = true;
    return BuildBoardMesh(rigid, cs, true, out, kDeckTopOverFlipper + kFlipperAboveDeckBone);   // true: placed where it was, never moved down onto its wheels
}

bool BuildBoardMesh(const BoardRig& r, const std::vector<FTr>& cs, bool positionsRecorded, Mesh& out, float deckTop) {
    out.Clear();
    const int n = (int)cs.size();
    if (!r.ok || r.deck >= n || !Fin(cs[r.deck])) return false;
    const Quat q = QNorm(TrQ(cs[r.deck]));
    V pos{cs[r.deck].px, cs[r.deck].py, cs[r.deck].pz};
    const V ax = Rot(q, V{1, 0, 0}), ay = Rot(q, V{0, 1, 0}), az = Rot(q, V{0, 0, 1});
    auto L2W = [&](float x, float y, float z) { return pos + ax * x + ay * y + az * z; };
    // the rigid layout of the wheels and trucks in deck space (riding figures, see board_mesh.h)
    const V wheelLocal[4] = {{23.4f, -8.2f, -2.7f}, {23.4f, 8.2f, -2.7f}, {-23.4f, -8.2f, -2.7f}, {-23.4f, 8.2f, -2.7f}};
    const V truckLocal[2] = {{21.3f, 0.f, -1.0f}, {-21.3f, 0.f, -1.0f}};
    if (!positionsRecorded) {   // old figure: set the board on its lowest wheel
        float lowest = 1e9f;
        for (const V& w : wheelLocal) lowest = std::min(lowest, (pos + ax * w.x + ay * w.y + az * w.z).z);
        pos.z += kWheelRadius - lowest;
    }
    auto boneOr = [&](int b, V rigid) {   // the recorded bone position when it is plausible, else the rigid one
        const V rw = pos + ax * rigid.x + ay * rigid.y + az * rigid.z;
        if (!positionsRecorded || b < 0 || b >= n || !Fin(cs[b])) return rw;
        const V p{cs[b].px, cs[b].py, cs[b].pz};
        return Len(p - rw) < 6.f ? p : rw;
    };
    V wheel[4], truck[2];
    for (int k = 0; k < 4; k++) wheel[k] = boneOr(r.wheel[k], wheelLocal[k]);
    for (int k = 0; k < 2; k++) truck[k] = boneOr(r.truck[k], truckLocal[k]);
    Out o{out, r.deck};

    // ---- deck: top (grip), bottom, edges; nose (+X) and tail kicks
    {
        constexpr int N = 64;
        uint32_t tl[N + 1], tr[N + 1], bl[N + 1], br[N + 1], sl0[N + 1], sl1[N + 1], sr0[N + 1], sr1[N + 1];
        for (int i = 0; i <= N; i++) {
            const float x = -kDeckHalfLength + 2.f * kDeckHalfLength * (float)i / N;
            const float w = HalfWidth(x), k = Kick(x), ks = KickSlope(x), ws = HalfWidthSlope(x);
            const float zt = deckTop + k, zb = deckTop - kDeckThick + k;
            const V nTop = ax * (-ks) + az, nBot = (ax * (-ks) + az) * -1.f;
            tl[i] = o.Vert(L2W(x, -w, zt), nTop, kBoardGrip);
            tr[i] = o.Vert(L2W(x, w, zt), nTop, kBoardGrip);
            bl[i] = o.Vert(L2W(x, -w, zb), nBot, kBoardUnder);
            br[i] = o.Vert(L2W(x, w, zb), nBot, kBoardUnder);
            const V nl = ax * ws + ay * -1.f, nr = ax * (-ws) + ay;   // outward normals of the outline
            sl0[i] = o.Vert(L2W(x, -w, zt), nl, kBoardWood); sl1[i] = o.Vert(L2W(x, -w, zb), nl, kBoardWood);
            sr0[i] = o.Vert(L2W(x, w, zt), nr, kBoardWood); sr1[i] = o.Vert(L2W(x, w, zb), nr, kBoardWood);
        }
        for (int i = 0; i < N; i++) {
            o.Quad(tl[i], tl[i + 1], tr[i + 1], tr[i]);
            o.Quad(bl[i], br[i], br[i + 1], bl[i + 1]);
            o.Quad(sl0[i], sl1[i], sl1[i + 1], sl0[i + 1]);
            o.Quad(sr0[i], sr0[i + 1], sr1[i + 1], sr1[i]);
        }
        // nose mark: a light arrow on the grip pointing to the nose
        const float zx = deckTop + 0.08f;
        const uint32_t a = o.Vert(L2W(36.f, 0.f, zx + Kick(36.f)), az, kBoardNose);
        const uint32_t b = o.Vert(L2W(29.f, -3.2f, zx + Kick(29.f)), az, kBoardNose);
        const uint32_t c = o.Vert(L2W(29.f, 3.2f, zx + Kick(29.f)), az, kBoardNose);
        o.Tri(a, b, c);
    }
    // ---- trucks and wheels
    for (int t = 0; t < 2; t++) {
        const V wa = wheel[t * 2], wb = wheel[t * 2 + 1];
        V axle;
        if (!Unit(wb - wa, axle)) axle = ay;
        const V mid = (wa + wb) * 0.5f;
        const float xt = t == 0 ? 21.3f : -21.3f;
        const V base = L2W(xt, 0.f, deckTop - kDeckThick);
        o.Tube(wa + axle * 1.2f, wb - axle * 1.2f, 0.7f, kBoardMetal);                                     // axle
        V e1, e2;
        {
            V h = az - axle * Dot(az, axle);
            if (!Unit(h, e1)) e1 = az;
            e2 = Cross(axle, e1);
        }
        o.Ellipsoid(mid + e1 * 0.6f, axle, e2, e1, 6.0f, 1.6f, 1.8f, kBoardMetal, 6, 14);                    // hanger
        o.Tube(mid + e1 * 0.6f, base, 1.3f, kBoardMetal);                                                   // kingpin / riser
        o.Ellipsoid(base - az * 0.4f, ax, ay, az, 3.6f, 3.4f, 0.5f, kBoardMetal, 4, 12);                    // baseplate
        (void)truck;
        for (int s = 0; s < 2; s++) {
            const V w = wheel[t * 2 + s];
            V p1;
            const V h = std::fabs(Dot(az, axle)) < 0.9f ? az : ax;
            if (!Unit(h - axle * Dot(h, axle), p1)) continue;
            o.Ellipsoid(w, p1, Cross(axle, p1), axle, kWheelRadius, kWheelRadius, 1.7f, kBoardWheel, 8, 18);
        }
    }
    for (auto& v : out.verts)
        for (float f : v.pos) if (!std::isfinite(f)) { out.Clear(); return false; }
    return true;
}

// ---- the game's own board model (board.glb), see board_mesh.h
uint32_t BoardPartColour(const std::string& material) {
    std::string n = material;
    for (char& c : n) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    auto has = [&](const char* w) { return n.find(w) != std::string::npos; };
    if (has("wheel")) return kBoardWheel;
    if (has("_gt_") || has("corps") || has("wood top")) return kBoardGrip;      // grip tape (top)
    if (has("_dg_") || has("graphic")) return kBoardUnder;                      // deck graphic (bottom)
    if (has("deck_default_clean_d_mat_2")) return kBoardMetal;                  // the bolt heads on the grip
    if (has("deck")) return kBoardWood;                                         // the deck's wood (edges, layers)
    return kBoardMetal;                                                         // hangers, base plates, bushings, bearings
}

bool LoadBoardModel(const std::string& bytes, BoardModel& out, std::string& err) {
    out = BoardModel{};
    BodyModel m;
    if (!LoadBodyModel(bytes, m, err, &BoardPartColour)) return false;
    int flipper = -1;
    for (size_t j = 0; j < m.joints.size(); j++) if (m.joints[j] == "SKXX_SkateSkel_Flipper") flipper = (int)j;
    if (flipper < 0) { err = "not a board model (no SKXX_SkateSkel_Flipper bone)"; return false; }
    const FTr& f = m.bind[(size_t)flipper];
    const Quat inv = QInv(QNorm(TrQ(f)));
    out.verts.reserve(m.verts.size());
    for (const BodyVertex& v : m.verts) {
        float p[3] = {v.pos[0] - f.px, v.pos[1] - f.py, v.pos[2] - f.pz}, nr[3] = {v.nrm[0], v.nrm[1], v.nrm[2]};
        QRotVec(inv, p[0], p[1], p[2]);
        QRotVec(inv, nr[0], nr[1], nr[2]);
        out.verts.push_back(MeshVertex{{p[0], p[1], p[2]}, {nr[0], nr[1], nr[2]}, v.rgba});
        int best = 0;
        for (int k = 1; k < 4; k++) if (v.weight[k] > v.weight[best]) best = k;
        out.wheel.push_back((char)(m.joints[(size_t)v.joint[best]].find("Wheel") != std::string::npos));
    }
    out.idx = m.idx;
    out.ok = !out.idx.empty();
    if (!out.ok) err = "the board model has no triangles";
    return out.ok;
}

bool PlaceBoardModel(const BoardModel& m, const FTr& deck, bool onWheels, int triBone, Mesh& out) {
    out.Clear();
    if (!m.ok || !Fin(deck)) return false;
    const Quat q = QNorm(TrQ(deck));
    out.verts.reserve(m.verts.size());
    float lowest = 1e9f;
    for (size_t i = 0; i < m.verts.size(); i++) {
        MeshVertex v = m.verts[i];
        QRotVec(q, v.pos[0], v.pos[1], v.pos[2]);
        QRotVec(q, v.nrm[0], v.nrm[1], v.nrm[2]);
        v.pos[0] += deck.px; v.pos[1] += deck.py; v.pos[2] += deck.pz;
        if (m.wheel[i]) lowest = std::min(lowest, v.pos[2]);
        out.verts.push_back(v);
    }
    if (onWheels && lowest < 1e8f)   // old figure: set the board on its lowest wheel, as the drawn board
        for (MeshVertex& v : out.verts) v.pos[2] -= lowest;
    out.idx = m.idx;
    out.triBone.assign(out.idx.size() / 3, (int16_t)triBone);
    for (auto& v : out.verts)
        for (float f : v.pos) if (!std::isfinite(f)) { out.Clear(); return false; }
    return true;
}

bool PlaceBoardModel(const BoardModel& m, const BoardPose& board, int triBone, Mesh& out) {
    const Quat q = QNorm(board.q);
    const FTr deck{q.x, q.y, q.z, q.w, board.p[0], board.p[1], board.p[2], 0, 1, 1, 1, 0};
    return PlaceBoardModel(m, deck, false, triBone, out);
}

// ---- the board as a solid for the Studio's foot handles, see board_mesh.h
int BoardSolidPoints(const FTr* cs, const PelvisRig& r, int s, float out[kBoardSolidPoints][3], float radius[kBoardSolidPoints]) {
    if (!cs || s < 0 || s > 1 || r.foot[s] < 0 || r.toe[s] < 0 || r.calf[s] < 0) return 0;
    const FTr &F = cs[r.foot[s]], &T = cs[r.toe[s]], &K = cs[r.calf[s]];
    const V A{F.px, F.py, F.pz}, B{T.px, T.py, T.pz};
    // the sole's normal: the foot's X, turned toward the knee (as the seating measures it)
    V sN = Rot(TrQ(F), V{1, 0, 0});
    if (Dot(sN, V{K.px - F.px, K.py - F.py, K.pz - F.pz}) < 0.f) sN = sN * -1.f;
    const V H = A - sN * Dot(A - B, sN);   // under the ankle, at the toe bone's level
    V fw, lat;
    if (!Unit(B - H, fw) || !Unit(Cross(sN, fw), lat)) return 0;
    constexpr float kTipAhead = 9.4f;   // the shoe goes this far past the toe bone (pelvis.cpp kShoeTipAhead, body.glb)
    const V pts[9] = {H, B, B + fw * kTipAhead, B + lat * kShoeHalfWidth, B - lat * kShoeHalfWidth,
                      H + lat * kShoeHeelHalfWidth, H - lat * kShoeHeelHalfWidth, A, (A + B) * 0.5f};
    // 2026-12-10 (owner's screenshot: the shoe went round the deck's side and the shin crossed it): the shin too, 5 points
    // from above the ankle to below the knee, each a ball of kShinRadius (the board grown by it)
    int np = 0;
    auto put = [&](V p, float rr) { out[np][0] = p.x; out[np][1] = p.y; out[np][2] = p.z; radius[np++] = rr; };
    for (const V& p : pts) put(p, 0.f);
    const V Kn{K.px, K.py, K.pz};
    for (int j = 1; j <= 5; j++) put(A + (Kn - A) * (j / 6.f), kShinRadius);
    return np;
}

namespace {
// how deep a ball of radius R centred at l (the Flipper's frame) is in the deck, the trucks or the wheels
float DepthInBoard(const V& l, float R) {
    float deepest = 0.f;
    // the deck: inside its outline (rounded ends) and between its bottom and the seat surface, both kicked
    const float end = l.x < 0.f ? -kDeckTailEnd : kDeckNoseEnd, ax = std::fabs(l.x), ay = std::fabs(l.y);
    const float flat = end - kDeckSolidHalfWidth;
    float edge;   // how far inside the outline
    if (ax <= flat) edge = kDeckSolidHalfWidth - ay;
    else edge = kDeckSolidHalfWidth - std::sqrt((ax - flat) * (ax - flat) + ay * ay);
    const float k = DeckKick(l.x), top = kDeckTopOverFlipper + k, bottom = kDeckBottomOverFlipper + k;
    if (edge + R > 0.f && l.z < top + R && l.z > bottom - R) deepest = std::max(deepest, std::min(edge + R, std::min(top + R - l.z, l.z - bottom + R)));
    // the trucks and wheels
    if (ax >= kTruckZoneIn - R && ax <= kTruckZoneOut + R && ay <= kDeckSolidHalfWidth + R && l.z < kDeckBottomOverFlipper + R && l.z > kWheelBottom - R) {
        const float d = std::min(std::min(ax - kTruckZoneIn + R, kTruckZoneOut + R - ax), std::min(kDeckSolidHalfWidth + R - ay, std::min(kDeckBottomOverFlipper + R - l.z, l.z - kWheelBottom + R)));
        deepest = std::max(deepest, d);
    }
    return deepest;
}
}

float BoardPenetration(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b, float grow, bool tip) {
    float all[kBoardSolidPoints][3], rad[kBoardSolidPoints];
    const int np = BoardSolidPoints(cs, r, s, all, rad);
    const Quat qi = QInv(QNorm(b.q));
    float deepest = 0.f;
    for (int i = 0; i < np; i++) {
        if (!tip && i == 2) continue;   // heel, ball, TIP, ... (BoardSolidPoints' order)
        const float R = rad[i] + grow;
        const V l = Rot(qi, V{all[i][0] - b.p[0], all[i][1] - b.p[1], all[i][2] - b.p[2]});   // in the Flipper's frame
        deepest = std::max(deepest, DepthInBoard(l, R));
    }
    return deepest;
}

float BoardSeatedPenetration(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b) {
    float all[kBoardSolidPoints][3], rad[kBoardSolidPoints];
    const int np = BoardSolidPoints(cs, r, s, all, rad);
    const Quat qi = QInv(QNorm(b.q));
    float deepest = 0.f;
    for (int i = 0; i < np; i++) {
        const V l = Rot(qi, V{all[i][0] - b.p[0], all[i][1] - b.p[1], all[i][2] - b.p[2]});
        if (rad[i] > 0.f) deepest = std::max(deepest, DepthInBoard(l, rad[i]));   // the shin, as any foot's
        else if (i <= 6 && i != 2) {   // heel, ball (the sole's middle) and their edges: how far under the surface
            const float end = l.x < 0.f ? -kDeckTailEnd : kDeckNoseEnd, ax = std::fabs(l.x), ay = std::fabs(l.y);
            const float flat = end - kDeckSolidHalfWidth;
            const float edge = ax <= flat ? kDeckSolidHalfWidth - ay : kDeckSolidHalfWidth - std::sqrt((ax - flat) * (ax - flat) + ay * ay);
            if (edge < 0.f) continue;
            const float sink = kDeckTopOverFlipper + kSoleOverDeck + DeckKick(l.x) - l.z;
            deepest = std::max(deepest, sink - ((i <= 1 ? kSeatedSink : kSeatedEdgeSink) - kBoardTouch));
        }
    }
    return deepest;
}

bool ColliderTip(const BoardFeet& from, const BoardFeet& to, int s, float seatW, float trust) {
    // 2026-12-11 (review): only for a heel up. With the toes up the tip is the point that rises into whatever is over it
    const bool toesBend = seatW >= 0.f && trust >= 0.5f && to.lift[s] > 0.f && to.knee[s] == from.knee[s] && to.turn[s] == from.turn[s] &&
                          to.roll[s] == from.roll[s] && to.rise[s] == from.rise[s] && to.slide[s][0] == from.slide[s][0] && to.slide[s][1] == from.slide[s][1];
    return !toesBend;
}

SoleTop SoleOverDeckTop(const FTr* cs, const PelvisRig& r, int s, const BoardPose& b) {
    SoleTop out;
    float all[kBoardSolidPoints][3], rad[kBoardSolidPoints];
    if (BoardSolidPoints(cs, r, s, all, rad) < 7) return out;
    const Quat q = QNorm(b.q), qi = QInv(q);
    // the sole's normal toward the knee, as BoardSolidPoints and the seating take it
    const FTr &F = cs[r.foot[s]], &K = cs[r.calf[s]];
    V sN = Rot(TrQ(F), V{1, 0, 0});
    if (Dot(sN, V{K.px - F.px, K.py - F.py, K.pz - F.pz}) < 0.f) sN = sN * -1.f;
    out.facing = Dot(sN, Rot(q, V{0, 0, 1})) > std::cos(kSoleTopFacingDeg * kPi / 180.f);
    for (int i = 0; i < 7; i++) {   // heel, ball, tip, ball edges, heel edges (BoardSolidPoints' order)
        const V l = Rot(qi, V{all[i][0] - b.p[0], all[i][1] - b.p[1], all[i][2] - b.p[2]});
        const float end = l.x < 0.f ? -kDeckTailEnd : kDeckNoseEnd, ax = std::fabs(l.x), ay = std::fabs(l.y);
        const float flat = end - kDeckSolidHalfWidth;
        const float edge = ax <= flat ? kDeckSolidHalfWidth - ay : kDeckSolidHalfWidth - std::sqrt((ax - flat) * (ax - flat) + ay * ay);
        if (edge < 0.f) continue;
        out.inside++;
        out.gap = std::min(out.gap, l.z - (kDeckTopOverFlipper + kSoleOverDeck + DeckKick(l.x)));
    }
    return out;
}

void BoardSolidLines(const BoardPose& b, std::vector<float>& seg) {
    seg.clear();
    const Quat q = QNorm(b.q);
    auto W = [&](float x, float y, float z) { V p = Rot(q, V{x, y, z}); return V{p.x + b.p[0], p.y + b.p[1], p.z + b.p[2]}; };
    auto line = [&](V a, V c) { seg.insert(seg.end(), {a.x, a.y, a.z, c.x, c.y, c.z}); };
    // the outline: the flat sides, then the rounded ends (nose +X, tail -X)
    constexpr int kN = 64;
    std::vector<float> ox, oy;
    const float flatN = kDeckNoseEnd - kDeckSolidHalfWidth, flatT = -kDeckTailEnd - kDeckSolidHalfWidth;
    for (int i = 0; i <= kN / 2; i++) {   // nose half-circle, from y = -w to +w
        const float a = -kPi / 2.f + kPi * (float)i / (kN / 2);
        ox.push_back(flatN + kDeckSolidHalfWidth * std::cos(a)); oy.push_back(kDeckSolidHalfWidth * std::sin(a));
    }
    for (int i = 0; i <= kN / 2; i++) {   // tail half-circle, from y = +w to -w
        const float a = kPi / 2.f + kPi * (float)i / (kN / 2);
        ox.push_back(-flatT + kDeckSolidHalfWidth * std::cos(a)); oy.push_back(kDeckSolidHalfWidth * std::sin(a));
    }
    const size_t m = ox.size();
    for (size_t i = 0; i < m; i++) {
        const size_t j = (i + 1) % m;
        for (float base : {kDeckBottomOverFlipper, kDeckTopOverFlipper})
            line(W(ox[i], oy[i], base + DeckKick(ox[i])), W(ox[j], oy[j], base + DeckKick(ox[j])));
        if (i % 4 == 0) line(W(ox[i], oy[i], kDeckBottomOverFlipper + DeckKick(ox[i])), W(ox[i], oy[i], kDeckTopOverFlipper + DeckKick(ox[i])));
    }
    // across the deck, every 10 cm on the seat surface (to see its kick)
    for (float x = -30.f; x <= 30.f; x += 10.f)
        line(W(x, -kDeckSolidHalfWidth, kDeckTopOverFlipper + DeckKick(x)), W(x, kDeckSolidHalfWidth, kDeckTopOverFlipper + DeckKick(x)));
    // the truck / wheel boxes
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        const float x0 = sgn * kTruckZoneIn, x1 = sgn * kTruckZoneOut, w = kDeckSolidHalfWidth;
        const float z0 = kWheelBottom, z1 = kDeckBottomOverFlipper;
        const V c[8] = {W(x0, -w, z0), W(x1, -w, z0), W(x1, w, z0), W(x0, w, z0), W(x0, -w, z1), W(x1, -w, z1), W(x1, w, z1), W(x0, w, z1)};
        for (int k = 0; k < 4; k++) { line(c[k], c[(k + 1) % 4]); line(c[4 + k], c[4 + (k + 1) % 4]); line(c[k], c[4 + k]); }
    }
}
