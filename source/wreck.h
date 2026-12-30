// PlaneCrash - the wreck's shape. The game never breaks an aircraft's hull; here it gets broken: caved in, burnt through, and in two or three pieces.
//
// The way of Enhanced Gore's flesh (gibs.cpp), one step further. Every vehicle has a list of its own of the model files it's drawn from (class kInfo), and the
// card reads a model's points and triangles, every frame anew, from where the model says (+0x38 of a buffer). So for a wreck the files are made once more in our
// own memory, only what leads to the points, with the points bent and torn, and only this one vehicle's list is pointed at them. Nothing of the game's is changed,
// others of the same kind stay whole, and it's put back before the wreck is let go.
//
// Facts of build 1.0.2.1 (checked by class before anything is written; another build: nothing happens):
//   vehicle +0x28 its drawing object; that one: +8 model, +0x140 file, +0x384 how many parts, +0x388 the list of them, 0x18 each, the info at +0x10
//   info: files from +0x18 on. File: +0x18 model, +8 and +0x38 lists of shapes and parts. Model: +0x50 four levels {shapes, how many}
//   shape: +8 parts, +0x10 how many. Part: +8 points' buffer, +0x40 {triangles' buffer, ...}. Buffer: +0x18 our side, +0x38 the card's, +0x40 what's in it
//   points: 8 bytes, 24 + 24 + 16 bits, counted from +0x60 by +0x70 of the data's head, +0x6C which axis is which
//   triangles: 3 numbers (groups, triangles, points used), 4 for each group (low 7 bits points - 1, next 7 triangles - 1), a number a triangle (3 x 7 bits), then
//   the groups' points (16 bits)
#pragma once
#include <array>
#include <unordered_map>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <d3d12.h>

namespace wreck {
constexpr uint64_t kInfo = 0x6514960, kFile = 0x618CD18, kFine = 0x62090C0, kModel = 0x61FFFD0, kPoints = 0x65F6FB0, kTris = 0x61E0360;
constexpr uint64_t kBody = 0x633E180;     // a thing in the world
constexpr size_t kBodySize = 0x110;
uint64_t base() { static const uint64_t b = reinterpret_cast<uint64_t>(getGameBase()); return b; }
bool peek(uint64_t a, void* to, size_t n) {
    if (a < 0x10000 || a >> 47) return false;
    __try { memcpy(to, reinterpret_cast<const void*>(a), n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> T at(uint64_t a) { T v{}; peek(a, &v, sizeof v); return v; }
uint64_t ptr(uint64_t a) { return at<uint64_t>(a); }
bool is(uint64_t a, uint64_t cls) { return a > 0x10000 && ptr(a) == base() + cls; }
bool put(uint64_t a, uint64_t v) {
    __try { InterlockedExchange64(reinterpret_cast<volatile long long*>(a), (long long)v); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// ---- How it is bent ----
struct P { float x, y, z; };
float hash(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFF) / 32767.5f - 1.f;
}
float noise(float x, float y, float z) {  // -1 to 1, smooth, about one hill in a unit
    const int i = int(std::floor(x)), j = int(std::floor(y)), k = int(std::floor(z));
    x -= float(i), y -= float(j), z -= float(k);
    const auto e = [](float t) { return t * t * (3 - 2 * t); };
    const auto m = [](float a, float b, float t) { return a + (b - a) * t; };
    const float u = e(x), v = e(y), w = e(z);
    return m(m(m(hash(i, j, k), hash(i + 1, j, k), u), m(hash(i, j + 1, k), hash(i + 1, j + 1, k), u), v), m(m(hash(i, j, k + 1), hash(i + 1, j, k + 1), u), m(hash(i, j + 1, k + 1), hash(i + 1, j + 1, k + 1), u), v), w);
}
float smooth(float a, float b, float t) { t = std::clamp((t - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }
struct P;
bool cockpitOf(const Entity& v, P* mid, float* wide = nullptr);
struct Opening { float y, side, along, across; };  // a piece of the roof that burnt away: its middle (side: how far round, in radii), half its length, half its width (in radii)
struct Dent { float y, x, z, wide, deep; };  // where on the hull (x, z: which way out), how wide, how deep
// A hollow in the ground, a long oval along a line: from the place x y (where it began: what's uneven about it is counted from there, so it can grow without changing) to both sides
// along dx dy. rise: how the ground there goes up along it.
struct Hollow {
    int id = 0;
    float x = 0, y = 0, z = 0, r = 7, deep = 0.9f, seed = 0, from = 0, to = 0, dx = 0, dy = 1, rise = 0;
    bool solid = true;   // one falls into it as well; not yet while the aircraft still slides
    bool told = false;   // what lies there knows
    float along(float px, float py) const { return std::clamp((px - x) * dx + (py - y) * dy, from, to); }
    float level(float px, float py) const { return z + rise * along(px, py); }
    bool in(const float* lo, const float* hi) const {  // does it reach into that box
        const float R = 1.7f * r;
        for (float t = from;; t += r) {
            t = std::min(t, to);
            const float a = x + dx * t, b = y + dy * t, h = z + rise * t, p = a - std::clamp(a, lo[0], hi[0]), q = b - std::clamp(b, lo[1], hi[1]);
            if (p * p + q * q < R * R && lo[2] < h + 0.5f && hi[2] > h - 0.5f) return true;
            if (t >= to) return false;
        }
    }
};
void across(const Hollow& a, float* x, float* y, float* at) {  // from the nearest place on its middle line, as if it were as wide everywhere: narrow at its ends
    const float t = std::clamp(*x * a.dx + *y * a.dy, a.from, a.to), T = std::min((a.to - a.from) / 2, 6 * a.r);
    const float e = std::max(0.f, std::max(t - (a.to - T), a.from + T - t)) / (T + a.r), k = 1 / std::sqrt(1 - e * e);
    *x = (*x - t * a.dx) * k, *y = (*y - t * a.dy) * k, *at = t;
}
float pitAt(const Hollow& a, float x, float y, bool exact);
float hollows(const std::vector<Hollow>& all, float x, float y, float z, bool exact) {  // all of them together: the deepest counts, and what one threw out doesn't lie in another
    float low = 0, high = 0;
    for (const Hollow& h : all) if (std::fabs(z - h.level(x, y)) < 1.5f) { const float d = pitAt(h, x, y, exact); low = std::fmin(low, d), high = std::fmax(high, d); }
    return low + high * std::fmax(0.f, 1 + low / 0.15f);
}
// What one stands on is made of triangles some metres large, and there can't be more of them. So beside a narrow hollow it slopes down where it should be level, and has no rim:
// one stood up to the knees in what's seen (measured: 36 cm too high all along the rim). What's seen follows it.
struct Sheet {
    struct Side { P c[3]; float by[3]; bool dirty; };   // the corners before, and how much higher each is now
    std::vector<Side> sides;
    std::unordered_map<int64_t, std::vector<uint32_t>> at;   // by squares of 4 m
    static int64_t key(int x, int y) { return int64_t(x) << 32 | uint32_t(y); }
    static int cell(float v) { return int(std::floor(v / 4)); }
    void add(const Side& s) {
        const uint32_t n = uint32_t(sides.size());
        sides.push_back(s);
        const auto lh = [&s](float P::*m, bool hi) { return hi ? std::max({s.c[0].*m, s.c[1].*m, s.c[2].*m}) : std::min({s.c[0].*m, s.c[1].*m, s.c[2].*m}); };
        for (int x = cell(lh(&P::x, false)); x <= cell(lh(&P::x, true)); ++x) for (int y = cell(lh(&P::y, false)); y <= cell(lh(&P::y, true)); ++y) at[key(x, y)].push_back(n);
    }
    bool higher(float x, float y, float z, float* by) const {  // by how much the ground one stands on has changed there; false: it's not known
        const auto it = at.find(key(cell(x), cell(y)));
        float best = 1.5f;
        if (it != at.end()) for (uint32_t i : it->second) {
            const Side& s = sides[i];
            const float x1 = s.c[1].x - s.c[0].x, y1 = s.c[1].y - s.c[0].y, x2 = s.c[2].x - s.c[0].x, y2 = s.c[2].y - s.c[0].y, det = x1 * y2 - x2 * y1;
            if (std::fabs(det) < 1e-4f) continue;
            const float u = ((x - s.c[0].x) * y2 - (y - s.c[0].y) * x2) / det, v = ((y - s.c[0].y) * x1 - (x - s.c[0].x) * y1) / det;
            if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) continue;
            const float off = std::fabs(s.c[0].z + u * (s.c[1].z - s.c[0].z) + v * (s.c[2].z - s.c[0].z) - z);
            if (off < best) best = off, *by = s.by[0] + u * (s.by[1] - s.by[0]) + v * (s.by[2] - s.by[0]);
        }
        return best < 1.5f;
    }
    bool in(const float* lo, const float* hi, bool all) const {  // is any of it changed there
        for (const Side& s : sides) if ((all || s.dirty) && (s.by[0] != 0 || s.by[1] != 0 || s.by[2] != 0)
            && std::max({s.c[0].x, s.c[1].x, s.c[2].x}) > lo[0] && std::min({s.c[0].x, s.c[1].x, s.c[2].x}) < hi[0] && std::max({s.c[0].y, s.c[1].y, s.c[2].y}) > lo[1] && std::min({s.c[0].y, s.c[1].y, s.c[2].y}) < hi[1]
            && std::max({s.c[0].z, s.c[1].z, s.c[2].z}) > lo[2] - 0.5f && std::min({s.c[0].z, s.c[1].z, s.c[2].z}) < hi[2] + 0.5f) return true;
        return false;
    }
};
bool g_oldRim = false;  // tests: what's seen as it was before
bool g_flat = true;  // the wreck keeps its shape: only the openings are burnt in it
struct Shape {
    bool flat = g_flat;
    P lo{}, hi{};
    float r = 3, zc = 0, len = 70, half = 33;  // the hull's radius and the height of its middle; half the span
    float cut[2] = {1e9f, -1e9f};              // the nose breaks off here, and the tail here
    struct Move { float yaw, roll, pitch, away, down; } move[2] = {};
    // the end of one wing, with the engine under it: which side (0: none), from where on, around what it turns, how it lies
    float wing = 0, wingCut = 1e9f, wingGround = 0;
    P wingAt{}, wingBy{};
    float wingYaw = 0;
    P glass{};                                 // the middle of the windscreen
    P pane{};                                  // the same, known for this model (what's found from the outline was 6 m behind it on the one airliner, on the nose of the 747)
    float seed = 0;
    float droop[2] = {0.1f, 0.3f};             // how far the wings hang
    bool heli = false;
    bool whole = true;                         // it stays in one piece: the hull only a little dented, so that the cabin inside stays inside; the wings suffer more
    std::vector<Dent> dents;
    std::vector<Opening> open;
    std::vector<Opening> next;                 // all of them, when only one is open yet (openNext)
    float firstAt = 1e9f;                      // the one nearest to there opens first; 1e9: all at once
    std::vector<P> rim;                        // on the skin, right at the openings' edges: where the game's scorch goes
    std::vector<P> fires;                      // where else it burnt
    struct Crease { float y, lean, deep, wide; };
    std::vector<Crease> creases;               // where the hull buckled: folds round it
    float tailAt = -1e9f, tail = 0, tailYaw = 0;  // from there on the tail hangs, how much, and to which side
    float fold[2] = {1e9f, 1e9f}, foldBy[2] = {};  // each wing (left, right) is broken there, and hangs from there on
    bool pit = false;                          // not an aircraft but a square of the map, with a crater (pit.h)
    std::vector<Hollow> holes;                 // seen from the square
    std::shared_ptr<const Sheet> sheet;        // what one stands on round there, as it is now; and where the square is
    P corner{};
    bool ceiling = false;                      // not the aircraft but something in its cabin: whatever of it is overhead in the openings has burnt away
    P in[4] = {};                              // how that lies in the aircraft: three axes and the place
    float ground = -1e9f;                      // how low the ground is, seen from the aircraft: nothing of a wing goes below
    float jag(const P& p) const { const float k = 3.2f / r; return r * (0.30f * noise(p.x * 0.55f * k, p.z * 0.55f * k, seed) + 0.13f * noise(p.x * 1.9f * k, p.z * 1.9f * k, seed + 9)); }
    int piece(const P& p) const {
        if (pit) return 0;
        if (heli && p.z > zc + 1.15f * r && p.y > -0.42f * len) return 0;  // the rotor
        if (wing != 0 && p.x * wing > wingCut + 0.5f * r * noise(p.y * 0.7f, p.z * 0.9f, seed + 17) && p.y > lo.y + 0.22f * len) return 3;
        const float y = p.y + jag(p);
        return y > cut[0] && std::fabs(p.x) < 1.12f * r ? 1 : y < cut[1] ? 2 : 0;  // a wing's root stays with the wing
    }
    // How far from the edge of the nearest opening in the roof, in metres, less than 0: in it. The edge is a long oval that wanders a little, never a zigzag.
    float edge(const P& p) const {
        const float dz = p.z - zc, rho = std::sqrt(p.x * p.x + dz * dz);
        float best = 1e9f;
        if (dz < 0 || rho < 0.72f * r || std::fabs(p.x) > 1.15f * r) return best;
        const float round = std::atan2(p.x, dz);
        for (const Opening& o : open) {
            const float a = (p.y - o.y) / o.along, b = (round - o.side) / o.across, q = std::pow(a * a * std::fabs(a) + b * b * std::fabs(b), 1 / 3.f);  // rounder than a box, fuller than an oval
            const float w = std::atan2(b, a), k = 1 + 0.10f * noise(std::cos(w) * 1.6f + o.y, std::sin(w) * 1.6f, seed + 31) + 0.045f * noise(std::cos(w) * 5 + o.y, std::sin(w) * 5, seed + 5);
            best = std::fmin(best, (q - k) * std::fmin(o.along, o.across * r));
        }
        return best;
    }
    // Long ones only, the frame's beams and ducts: some are longer than an opening, with their ends and their middle under the roof that's left. Whether any of it hangs in one.
    bool hangs(const P& a, const P& b, const P& c) const {
        if (open.empty() || std::fmax(std::fabs(a.y - b.y), std::fmax(std::fabs(b.y - c.y), std::fabs(a.y - c.y))) < 0.35f * r) return false;
        for (int u = 0; u <= 12; ++u) for (int v = 0; v <= 12 - u; ++v) {
            const float x = float(u) / 12, y = float(v) / 12, z = 1 - x - y;
            const P e{a.x * z + b.x * x + c.x * y, a.y * z + b.y * x + c.y * y, a.z * z + b.z * x + c.z * y};
            const float up = e.z - zc;
            if (up < 0.55f * r) continue;
            const float k = r / std::sqrt(e.x * e.x + up * up);
            if (edge({e.x * k, e.y, zc + up * k}) < -0.1f) return true;
        }
        return false;
    }
    // How it burnt there: 0 not at all, from about 0.5 on black. Only the frame inside: on the skin it's the game's own scorch (scorch() in main.cpp).
    float burnt(const P& p) const {
        if (open.empty()) return 0;
        const float dz = p.z - zc, rho = std::sqrt(p.x * p.x + dz * dz), k = 3.2f / r, ax = std::fabs(p.x);
        if (dz < -0.3f * r) return 0;  // under the cabin's floor: a flat belly (jet2) lies nearer to the middle than the hull's sides and was taken for the frame inside
        const float wander = 0.55f * noise(p.y * 0.16f * k + 3, p.x * 0.16f * k, dz * 0.16f * k + seed) + 0.28f * noise(p.y * 0.55f * k, p.x * 0.55f * k, dz * 0.55f * k + seed + 41) + 0.12f * noise(p.y * 1.9f * k, p.x * 1.9f * k, dz * 1.9f * k + seed + 43);
        float b = 0;
        const bool in = rho < 0.86f * r;  // the frames inside: all of them
        for (const Opening& o : open) {
            const float a = std::fmax(0.f, std::fabs(p.y - o.y) - o.along) / r;
            if (in) { b = std::fmax(b, 1.3f - 0.8f * a); continue; }
        }
        return b <= 0 ? 0 : std::fmax(0.f, 0.5f + 1.7f * (b + (in ? 0.2f : 0.5f) * wander - 0.5f));  // over within a metre or so
    }
    // How long a triangle's side may be there: short where the soot ends, at the openings' edges and in folds.
    float fine(const P& p, float by) const {
        if (pit) {
            float best = 1e9f;
            for (const Hollow& h : holes) { float x = p.x - h.x, y = p.y - h.y, t; across(h, &x, &y, &t); const float d = std::hypot(x, y) / h.r; best = std::fmin(best, d < 1.45f ? 0.42f * by : d < 2 ? 1.2f * by : 1e9f); }
            if (float f = 0; best > 1.6f * by && sheet && !g_oldRim && sheet->higher(p.x + corner.x, p.y + corner.y, p.z + corner.z, &f) && f != 0) best = 1.6f * by;
            return best;
        }
        const float dz = p.z - zc, rho = std::sqrt(p.x * p.x + dz * dz), ax = std::fabs(p.x), k = r / 3.3f;
        if (rho < 0.86f * r) return 1e9f;
        float w = ax < 1.12f * r ? 0.62f : 1.1f;
        if (ax > 1.2f * r) { const int i = p.x > 0; if (std::fabs(ax - fold[i]) < 1.1f * r) w = 0.45f; }
        else for (const Crease& c : creases) if (std::fabs(p.y + c.lean * dz - c.y) < 2.2f * c.wide) w = 0.3f;
        if (!open.empty()) {
            if (std::fabs(edge(p)) < 0.35f * k) w = std::fmin(w, 0.24f);
        }
        return std::fmax(w * k, 0.09f) * by;
    }
    bool hole(const P& p) const {  // burnt through
        if (!open.empty()) return edge(p) < 0;
        const float dz = p.z - zc, rho = std::sqrt(p.x * p.x + dz * dz);
        if (rho < 0.86f * r || rho > 1.35f * r || std::fabs(p.x) > 1.12f * r || p.y > hi.y - 0.07f * len || p.y < lo.y + 0.12f * len) return false;
        const float k = 3.2f / r, up = dz / r;
        const float n = 0.75f * noise(p.y * 0.16f * k, p.x * 0.22f * k, seed + 31) + 0.35f * noise(p.y * 0.6f * k, std::atan2(p.x, dz) * 1.7f, seed + 5);
        return n > (whole ? 0.70f - 0.34f * smooth(-0.1f, 0.8f, up) : 0.62f - 0.62f * smooth(-0.1f, 0.8f, up));
    }
    P bend(P p, int where) const {
        if (pit) {
            float h = hollows(holes, p.x, p.y, p.z, true), f = 0;
            if (sheet && !g_oldRim && sheet->higher(p.x + corner.x, p.y + corner.y, p.z + corner.z, &f)) {
                const float d = h - f, most = d > 0 ? 0.07f : 0.3f;  // no higher than one's soles; a little lower isn't noticed, and it's steeper that way
                h = f + most * std::tanh(d / most);
            }
            p.z += h;
            return p;
        }
        if (flat && whole) return p;
        const float k = 3.2f / r;
        const P o = p;
        const float ax = std::fabs(o.x);
        // the hull caves in from above, most where it burnt
        const float body = 1 - smooth(1.05f * r, 1.7f * r, ax);
        const float cave = std::clamp(0.30f + 0.42f * noise(o.y * 0.085f * k, 3.3f, seed), 0.04f, 0.62f) * (heli ? 0.6f : 1.f) * (whole ? 0.05f : 1.f);
        const float floor = zc - r, h = o.z - floor;
        if (h > 0) p.z = floor + (h < 2.2f * r ? h * (1 - cave * body * smooth(0, 1.6f * r, h)) : h - 2.2f * r * cave * body);
        p.x *= 1 + 0.22f * cave * body * smooth(0, r, h) * (1 - smooth(1.4f * r, 2.f * r, h));
        // blows from outside: deep dents
        const float dz = o.z - zc, rho = std::sqrt(o.x * o.x + dz * dz) + 1e-3f;
        if (rho < 1.5f * r)
            for (const Dent& d : dents) {
                const float a = o.y - d.y, b = o.x - d.x, c = dz - d.z, q = (a * a + b * b + c * c) / (d.wide * d.wide);
                if (q >= 1) continue;
                const float f = (whole ? (o.y < tailAt || o.y > hi.y - 0.1f * len ? 0.62f : 0.36f) : 1.f) * d.deep * (1 - q) * (1 - q) * std::min(1.f, rho / r);
                p.x -= f * o.x / rho, p.z -= f * dz / rho;
            }
        // folds round it, where it buckled: in, and out on both sides of that
        if (whole && rho > 0.8f * r && ax < 1.15f * r)
            for (const Crease& c : creases) {
                const float t = (o.y + c.lean * dz - c.y) / c.wide, q = std::fabs(t);
                if (q > 2.4f) continue;
                // one sharp line inwards, the sheet beside it pushed out a little; not all the way round
                const float f = c.deep * (q < 1 ? 1.25f - 1.6f * q : -0.35f * (2.4f - q) / 1.4f) * smooth(-0.35f, 0.35f, noise(std::atan2(o.x, dz) * 0.9f, c.y, seed + 21) + 0.15f);
                p.x -= f * o.x / rho, p.z -= f * dz / rho;
            }
        // what's left of the roof beside an opening went soft and hangs down a little
        if (!open.empty()) {
            const float e = edge(o);
            if (e < 0.6f * r) p.z -= r * (0.07f + 0.06f * noise(o.y * 0.5f * k, o.x * 0.5f * k, seed + 12)) * (1 - smooth(-0.05f * r, 0.6f * r, e));
        }
        // the nose is pushed in
        const float n0 = hi.y - (whole ? 0.045f : 0.13f) * len;  // whole: only what's before the cockpit
        if (o.y > n0 && !heli) {
            const float t = o.y - n0;
            p.y = n0 + t * (0.62f + 0.16f * noise(o.x * 0.7f * k, o.z * 0.7f * k, seed + 3));
            p.z -= (whole ? 0.1f : 0.18f) * t * smooth(0, 0.13f * len, t);
        }
        // wings hang and are wavy
        if (ax > 1.2f * r && o.y > lo.y + 0.2f * len) {
            const float t = (ax - 1.2f * r) / std::max(1.f, half - 1.2f * r);
            p.z -= droop[o.x > 0] * t * t * half * 0.45f;
            if (!whole) p.z += 0.22f * r * noise(o.x * 0.35f * k, o.y * 0.35f * k, seed + 7) * std::min(1.f, 4 * t), p.y += 0.12f * r * noise(o.x * 0.5f * k, o.y * 0.3f * k, seed + 8) * std::min(1.f, 4 * t);
        }
        // each wing is broken somewhere: from there on it hangs, wrinkled at the break
        if (whole && !heli && ax > 1.2f * r && o.y > lo.y + 0.2f * len) {
            const int i = o.x > 0;
            // sheet metal: flat on both sides of the break, and the break itself a line; beside it one buckle that dies away
            const float d = ax - fold[i] + 0.16f * (o.y - lo.y - 0.5f * len);
            const float by1 = std::fabs(d + 0.45f * r) / (0.40f * r);
            if (by1 < 1) p.z += 0.30f * r * foldBy[i] * (1 - by1);
            if (d > 0) {
                const float soft = 0.10f * r, t = d < soft ? d * d / (2 * soft) : d - soft / 2, a = foldBy[i];
                p.z -= std::sin(a) * t, p.x -= (o.x > 0 ? 1.f : -1.f) * (1 - std::cos(a)) * t;
                const float e = d - 0.45f * (half - fold[i]);  // farther out it's bent back a little: it struck the ground
                if (e > 0) p.z += std::sin(0.45f * a) * e;
            }
        }
        // the tail hangs, bent where the hull gave way
        if (whole && o.y < tailAt) {
            const float d = tailAt - o.y, t = d < 1.2f * r ? d * d / (2.4f * r) : d - 0.6f * r;
            p.z -= std::sin(tail) * t, p.y += (1 - std::cos(tail)) * t, p.x += std::sin(tailYaw) * t;
        }
        // crumpled all over
        const float c1 = (whole ? 0.003f : 0.055f) * r, f1 = 0.95f * k;
        p.x += c1 * noise(o.x * f1, o.y * f1, o.z * f1 + seed), p.y += c1 * noise(o.x * f1 + 40, o.y * f1, o.z * f1 + seed), p.z += c1 * noise(o.x * f1, o.y * f1 + 40, o.z * f1 + seed);
        // the torn edges stand out and in
        for (int i = 0; i < 2; ++i) {
            const float d = std::fabs(o.y + jag(o) - cut[i]);
            if (d < 0.6f * r && rho < 1.5f * r) {
                const float f = (1 - d / (0.6f * r)) * (0.05f + 0.24f * noise(std::atan2(o.x, dz) * 2.6f, float(i * 7 + where), seed + 2)) * r;
                p.x += f * o.x / rho, p.z += f * dz / rho;
            }
        }
        if (whole && ax > 1.2f * r && p.z < ground) p.z = ground + 0.03f * (p.z - ground);  // it lies on the ground
        if (!where) return p;
        if (where == 3) {
            const float s = std::sin(wingYaw), c = std::cos(wingYaw), x = p.x - wingAt.x, y = p.y - wingAt.y;
            return {wingAt.x + x * c - y * s + wingBy.x, wingAt.y + x * s + y * c + wingBy.y, p.z + wingBy.z};
        }
        // the piece that broke off lies there by itself
        const Move& m = move[where - 1];
        const float pivot = cut[where - 1];
        P q{p.x, p.y - pivot, p.z - (zc - r)};
        float s = std::sin(m.roll), c = std::cos(m.roll);
        q = {q.x * c + (q.z - r) * s, q.y, (q.z - r) * c - q.x * s + r};
        s = std::sin(m.pitch), c = std::cos(m.pitch);
        q = {q.x, q.y * c - q.z * s, q.y * s + q.z * c};
        s = std::sin(m.yaw), c = std::cos(m.yaw);
        q = {q.x * c - q.y * s, q.x * s + q.y * c, q.z};
        return {q.x, q.y + pivot + (where == 1 ? m.away : -m.away), q.z + (zc - r) - m.down};
    }
};
// Where the pilots' windscreen is, as the aircraft sees it, and how far its panes reach to either side: from where they sit, which every aircraft of the game knows.
bool cockpitOf(const Entity& v, P* mid, float* wide) {
    const uint64_t model = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v);
    float x = 0;
    if (model == 0x719E595BD68E4625ull) *mid = {0, 30.35f, -1.3f}, x = 1.75f;  // measured
    else if (model == 0xC4B9356855245200ull) *mid = {0, 19.4f, 1.1f}, x = 1.35f;
    else {
        const auto bone = [&](const char* n, Vector3* at) {
            const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(v, int(joaat(n)));
            if (b <= 0) return false;
            *at = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(v, b));
            return true;
        };
        Vector3 seat{}, side{};
        if (!bone("seat_dside_f", &seat)) return false;
        x = std::fabs(seat.x) > 0.1f ? 2.1f * std::fabs(seat.x) : 0.4f;
        if (bone("window_lf", &side)) x = std::clamp(std::fabs(side.x), 0.35f, 1.2f);
        *mid = {0, seat.y + 0.7f, seat.z + 0.45f};
    }
    if (wide) *wide = x;
    return true;
}

// ---- The copies ----
struct Points { uint64_t buffer, data, gpu; uint32_t first, n; size_t size; uint64_t tris, triData; uint32_t triCount; uint64_t list; uint64_t part = 0, form = 0, shape = 0; int lod = 0; uint32_t mat = 0; size_t toPoints = SIZE_MAX, toTris = SIZE_MAX; };  // one part of a model
// From a thing's own space to the aircraft's: its axes and its place. The drawing objects have them at +0x40: three axes, then the place in squares of 32 m.
struct Place {
    P x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, at{};
};
bool placeOf(uint64_t draw, uint64_t from, Place* p) {  // where a drawing object is, seen from another
    struct Raw { float m[12]; float at[3]; int16_t sq[2]; } u, v;
    static_assert(sizeof u == 64);
    if (!peek(draw + 0x40, &u, sizeof u) || !peek(from + 0x40, &v, sizeof v)) return false;
    const P d{u.at[0] - v.at[0] + 32.f * float(u.sq[0] - v.sq[0]), u.at[1] - v.at[1] + 32.f * float(u.sq[1] - v.sq[1]), u.at[2] - v.at[2]};
    const auto seen = [&v](float x, float y, float z) { return P{x * v.m[0] + y * v.m[1] + z * v.m[2], x * v.m[4] + y * v.m[5] + z * v.m[6], x * v.m[8] + y * v.m[9] + z * v.m[10]}; };
    p->x = seen(u.m[0], u.m[1], u.m[2]), p->y = seen(u.m[4], u.m[5], u.m[6]), p->z = seen(u.m[8], u.m[9], u.m[10]), p->at = seen(d.x, d.y, d.z);
    return std::isfinite(p->at.x + p->at.y + p->at.z + p->x.x + p->y.y + p->z.z);
}
struct Copy { uint64_t file = 0, model = 0; std::map<uint64_t, std::pair<uint64_t, std::vector<uint8_t>>> blocks, first;  std::vector<Points> parts; std::vector<uint8_t> room; uint64_t newFile = 0, newModel = 0; };
struct Slot { uint64_t at, was, now; };
struct Thing { uint64_t body, draw, model, now; };  // something in the cabin: what it was drawn from, and from what now
// The card finds a model's triangles (and in some passes its points) by a view of them, made when the model was loaded.
struct Views { std::vector<uint64_t> own; uint32_t n = 0; };
void* device() { return ptr(base() + 0x75DF048) ? reinterpret_cast<void*>(ptr(base() + 0x75DF048)) : nullptr; }
// The game's shaders find such a view by its number in the game's own list (where it is, less where the list begins), so ours have to be in that list. A view in a list of
// our own has a number far outside: the hull was missing then, or the card read where nothing is and was reset. The list is 32 bytes for each place; the free ones are a
// chain, each with the number of the next, the last with -1. At its end there are some 190,000 in a row that were never used: we take a few of the very last, once.
std::mutex g_placesLock;
auto& g_places = *new std::vector<uint64_t>;
bool ownPlaces(uint64_t view) {  // view: any view the game made
    static int tried = 0;
    if (tried) return tried > 0;
    tried = -1;
    MEMORY_BASIC_INFORMATION m{};
    if (!view || !VirtualQuery(reinterpret_cast<void*>(view), &m, sizeof m)) return false;
    const uint64_t first = reinterpret_cast<uint64_t>(m.AllocationBase);
    if (!VirtualQuery(m.AllocationBase, &m, sizeof m) || m.State != MEM_COMMIT) return false;
    const uint32_t n = uint32_t(std::min<uint64_t>(m.RegionSize / 32, 4u << 20)), want = 6144, sure = 8192;
    std::vector<uint8_t> d(size_t(n) * 32);
    if (n < 65536 || !peek(first, d.data(), d.size())) return false;
    const auto next = [&d](uint32_t i) { uint32_t w; memcpy(&w, d.data() + size_t(i) * 32, 4); return w; };
    for (uint32_t e = n - 1; e > sure && e + 170000 > n; --e) {
        if (next(e) != 0xFFFFFFFFu) continue;
        uint32_t k = 0;
        while (k < sure && next(e - k - 1) == e - k) ++k;
        if (k < sure) continue;
        const uint32_t last = e - want;  // the chain ends here from now on
        auto* w = reinterpret_cast<volatile long*>(first + uint64_t(last) * 32);
        if (InterlockedCompareExchange(w, -1, long(last + 1)) != long(last + 1)) return false;
        for (uint32_t i = last + 1; i <= e; ++i) g_places.push_back(first + uint64_t(i) * 32);
        logf("wreck: %u places of the game's %u for views are ours, from %u on", want, n, last + 1);
        tried = 1;
        return true;
    }
    logf("wreck: the game's list of views isn't the way it's known (%u places)", n);
    return false;
}
bool viewList(uint32_t most, uint64_t anyView, Views* v) {
    std::lock_guard<std::mutex> l(g_placesLock);
    if (!ownPlaces(anyView) || g_places.size() < most || !device()) return false;
    v->own.assign(g_places.end() - ptrdiff_t(most), g_places.end());
    g_places.resize(g_places.size() - most);
    return true;
}
void giveBack(Views* v) {
    std::lock_guard<std::mutex> l(g_placesLock);
    g_places.insert(g_places.begin(), v->own.begin(), v->own.end());
    v->own.clear();
}
uint64_t view(Views* v, const Card& card, size_t from, size_t bytes, int kind) {
    if (v->n >= v->own.size()) return 0;
    struct { int format, dim; uint32_t map, pad; uint64_t first; uint32_t n, stride, flags, pad2; } d{kind == 0 ? 39 : kind == 1 ? 0 : 42, 1, 0x1688, 0, from / 4, uint32_t(bytes / 4), kind == 1 ? 4u : 0u, kind == 0 ? 1u : 0u, 0};
    const uint64_t at = v->own[v->n];
    void* dev = device();
    __try { (*reinterpret_cast<void(__stdcall***)(void*, void*, const void*, uint64_t)>(dev))[18](dev, card.what, &d, at); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    ++v->n;
    return at;
}
void unmap(Card& c) {  // written once: a layer that keeps such memory in step with the card's has nothing to do any more
    __try { (*reinterpret_cast<void(__stdcall***)(void*, unsigned, const void*)>(c.what))[9](c.what, 0, nullptr); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    c.at = nullptr;
}
// What was written goes over into the card's own memory, once: read from ours, every frame has to wait for it (30 frames a second became 14).
struct Mover { ID3D12CommandQueue* queue = nullptr; ID3D12CommandAllocator* room = nullptr; ID3D12GraphicsCommandList* list = nullptr; ID3D12Resource *to = nullptr, *back = nullptr; volatile uint32_t* seen = nullptr; int stage = 0, waited = 0; long said = 0; int rest = 30; };
constexpr uint32_t kMark = 0x5AFEC0DE;
// One queue for all of it, kept for good (make() goes one at a time). A new one for each thing, kept as long as its wreck, made dozens of them after a few airliners, and
// the graphics driver gave up (0x887A0020, with nothing of the game's running).
Mover g_mover;
bool moveRaw(ID3D12Device* dev, ID3D12Resource* from, size_t bytes, Mover* m) {
    __try {
        D3D12_HEAP_PROPERTIES heap = {};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT, heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC d = {};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, d.Width = bytes, d.Height = 1, d.DepthOrArraySize = d.MipLevels = 1, d.SampleDesc.Count = 1, d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        m->stage = 1;
        if ((m->said = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&m->to))) < 0) return false;
        // a word of its end comes back to us: that is how it's known to be over (larp has no signal on such a queue)
        if (!m->back) {
        heap.Type = D3D12_HEAP_TYPE_READBACK, d.Width = 256;
        if ((m->said = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&m->back))) < 0) return false;
        void* p = nullptr;
        if ((m->said = m->back->Map(0, nullptr, &p)) < 0) return false;
        m->seen = static_cast<volatile uint32_t*>(p);
        }
        *m->seen = 0;
        D3D12_COMMAND_QUEUE_DESC q = {};
        q.Type = D3D12_COMMAND_LIST_TYPE_COPY;
        m->stage = 2;
        if (!m->queue && (m->said = dev->CreateCommandQueue(&q, __uuidof(ID3D12CommandQueue), reinterpret_cast<void**>(&m->queue))) < 0) return false;
        m->stage = 3;
        if (m->room ? (m->said = m->room->Reset()) < 0 : (m->said = dev->CreateCommandAllocator(q.Type, __uuidof(ID3D12CommandAllocator), reinterpret_cast<void**>(&m->room))) < 0) return false;
        m->stage = 4;
        if (m->list ? (m->said = m->list->Reset(m->room, nullptr)) < 0 : (m->said = dev->CreateCommandList(0, q.Type, m->room, nullptr, __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void**>(&m->list))) < 0) return false;
        m->stage = 6;
        m->list->CopyBufferRegion(m->to, 0, from, 0, bytes);
        D3D12_RESOURCE_BARRIER b = {};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION, b.Transition.pResource = m->to, b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST, b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        m->list->ResourceBarrier(1, &b);
        m->list->CopyBufferRegion(m->back, 0, m->to, bytes - 4, 4);
        if ((m->said = m->list->Close()) < 0) return false;
        m->stage = 7;
        ID3D12CommandList* one = m->list;
        m->queue->ExecuteCommandLists(1, &one);
        m->stage = 8;
        for (int i = 0; i < 5000 && *m->seen != kMark; ++i) Sleep(1), ++m->waited;
        if (*m->seen != kMark) return false;
        Sleep(m->rest);
        m->stage = 9;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m->said = long(GetExceptionCode()); return false; }
}
bool intoTheCard(Card* c, size_t bytes, std::vector<IUnknown*>* later) {
    static std::mutex one;
    std::lock_guard<std::mutex> l(one);
    Mover& m = g_mover;
    m.rest = bytes < (8u << 20) ? 8 : 30;
    static bool stuck = false;
    if (stuck) return false;
    m.to = nullptr, m.waited = 0, m.stage = 0, m.said = 0;
    const bool ok = moveRaw(static_cast<ID3D12Device*>(device()), static_cast<ID3D12Resource*>(c->what), bytes, &m);
    if (!ok) logf("wreck: not into the card's memory: step %d, %lX", m.stage, m.said);
    else logf("wreck: %.0f MB moved in %d ms, from %llX to %llX+%zX", double(bytes) / 1048576, m.waited, c->gpu, m.to->GetGPUVirtualAddress(), bytes);
    if (m.stage == 8) { c->what = nullptr, stuck = true; return false; }  // still busy, perhaps: nothing of it may ever be freed
    if (!ok) { if (m.to) later->push_back(m.to); return false; }
    later->push_back(static_cast<ID3D12Resource*>(c->what));
    c->what = m.to, c->gpu = m.to->GetGPUVirtualAddress();
    return true;
}
int g_viewKind = 0;  // 0 plain bytes, 1 numbers of four bytes in a row, 2 typed
#include "roof.h"
struct Wreck {
    Entity v{};
    uint64_t draw = 0;
    Shape shape;
    std::vector<uint64_t> infos, files;
    std::vector<Swap> roof;             // pieces of the hull to stand on, changed
    std::vector<std::unique_ptr<Wreck>> burnt;  // things of the cabin whose ceiling is gone, made anew
    std::vector<uint64_t> bodies;       // which those are
    std::thread burning;
    std::atomic<int> burnState{0};      // 0 nothing, 1 being made, 2 made
    std::vector<uint64_t> felt;         // things of the cabin whose roof was looked at
    std::vector<Thing> things;          // of the cabin: burnt, not drawn any more
    double nextLook = 0;
    Vector3 spot{};                     // where it lay when it was last seen, and what it is
    uint64_t kind = 0;
    bool known = false;                 // its shape is one it had before
    bool waits = false;                 // the same with the other opening as well: shown when that one opens
    size_t hullRoof = 0;                // how many of `roof` are the hull's, not the cabin's
    bool more = false;                  // files of the same aircraft that the game loaded later on
    std::vector<std::unique_ptr<Copy>> copies;
    std::vector<Slot> slots;
    Card card;
    std::vector<IUnknown*> later;       // what the move needed: goes a while after
    double laterAt = 0;
    Views views;
    size_t bytes = 0;
    int points = 0, gone = 0;
    double ms = 0;
    std::atomic<bool> planned{false};   // it's known where the openings come
    std::atomic<int> state{0};  // 0 being made, 1 made, 2 shown, 3 let go, -1 failed
    double freeAt = 0;
    std::thread by;
};
auto& g_all = *new std::deque<std::unique_ptr<Wreck>>;  // never taken apart: when the plugin goes, the game may still be drawing from it

bool walk(uint64_t file, Copy* c) {  // everything of it that leads to the points
    c->file = is(file, kFile) ? file : 0, c->model = c->file ? ptr(file + 0x18) : file;  // or a model by itself
    file = c->file;
    const auto add = [c](uint64_t a, size_t n) {
        if (!a || c->blocks.count(a)) return a != 0;
        std::vector<uint8_t> d(n);
        if (!peek(a, d.data(), n)) return false;
        c->blocks[a] = {0, std::move(d)};
        return true;
    };
    if (!(is(c->model, kFine) || is(c->model, kModel)) || (file && !add(file, 0xC0)) || !add(c->model, 0x110)) return false;
    if (file) for (int t : {0x08, 0x38}) {  // lists beside it: as far as they can be read
        const uint64_t a = ptr(file + t);
        // They're longer than 0xC00 (up to 0x2860 seen), and an aircraft that has blown up is drawn from the far end of them: cut short, its hull was missing or the
        // card got stuck. So all of it, as far as it can be read.
        size_t n = 0x6000;
        for (uint8_t b; n > 0x400 && !peek(a + n - 1, &b, 1);) n -= 0x400;
        if (a && !add(a, n)) return false;
    }
    for (int lod = 0; lod < 4; ++lod) {
        const uint64_t l = ptr(c->model + 0x50 + 8 * lod);
        if (!l) continue;
        const uint64_t shapes = ptr(l);
        const int n = at<uint16_t>(l + 8);
        if (!n) continue;
        if (n > 256 || !add(l, 0x10) || !add(shapes, size_t(n) * 8)) return false;
        for (int i = 0; i < n; ++i) {
            const uint64_t s = ptr(shapes + 8 * i), parts = ptr(s + 8);
            const int m = at<uint16_t>(s + 0x10);
            if (!s || m > 256 || !add(s, 0x40)) return false;
            if (!m) continue;
            if (!add(parts, size_t(m) * 8)) return false;
            for (int j = 0; j < m; ++j) {
                const uint64_t p = ptr(parts + 8 * j), b = ptr(p + 8), list = ptr(p + 0x40), tri = ptr(list);
                if (!p || !is(b, kPoints)) continue;
                Points q{b, ptr(b + 0x18), ptr(b + 0x38), 0, 0, 0, 0, 0, 0, 0};
                const uint64_t f = ptr(b + 0x40);
                uint32_t off[52] = {};
                uint8_t size[52] = {}, format = at<uint8_t>(f + 0x104);
                if (!q.data || !q.gpu || !peek(f, off, sizeof off) || !peek(f + 0xD0, size, sizeof size) || size[0] != 8 || format != 16) continue;
                q.first = off[0], q.n = at<uint32_t>(f + 0x138) >> 10;
                if (!q.n || q.n > 65536) continue;
                q.size = q.first + size_t(q.n) * 8;
                for (int k = 0; k < 52; ++k) if (size[k] && off[k] < 0x8000000) q.size = std::max(q.size, size_t(off[k]) + size_t(size[k]) * q.n);
                if (q.size > (32u << 20)) continue;
                if (!add(p, 0x50) || !add(b, 0x50) || !add(f, 0x140)) return false;
                q.part = p, q.form = f, q.shape = s, q.lod = lod, q.mat = at<uint16_t>(ptr(s + 0x20) + 2 * uint64_t(j));
                if (list && is(tri, kTris)) {
                    q.tris = tri, q.triData = ptr(tri + 0x18), q.triCount = at<uint32_t>(tri + 8);
                    if (!q.triData || !ptr(tri + 0x38) || q.triCount > (4u << 20) || !add(list, 0x40) || !add(tri, 0x60)) q.tris = 0;
                    else q.list = list;
                }
                c->parts.push_back(q);
            }
        }
    }
    return !c->parts.empty();
}
#include "mesh.h"
struct Order { int x, y, z; };
Order orderOf(uint32_t o) { return o == 0 ? Order{2, 1, 0} : o == 1 ? Order{1, 2, 0} : Order{0, 1, 2}; }
bool readPoints(const Points& q, std::vector<uint8_t>* d, std::vector<P>* out) {
    d->resize(q.size);
    if (!peek(q.data, d->data(), q.size)) return false;
    float from[3], by[3];
    uint32_t o;
    memcpy(from, d->data() + 0x60, 12), memcpy(&o, d->data() + 0x6C, 4), memcpy(by, d->data() + 0x70, 12);
    const Order r = orderOf(o);
    out->resize(q.n);
    for (uint32_t i = 0; i < q.n; ++i) {
        uint32_t a[2];
        memcpy(a, d->data() + q.first + size_t(i) * 8, 8);
        const float w[3] = {float(a[0] >> 8) * by[0] + from[0], float((a[0] & 0xFF) | (a[1] & 0xFFFF) << 8) * by[1] + from[1], float(a[1] >> 16) * by[2] + from[2]};
        (*out)[i] = {w[r.x], w[r.y], w[r.z]};
    }
    return true;
}
// Where a hole begins: the corners that lie in an opening, of triangles that reach out of it, come to its edge (along the triangle's side), so the edge is a line, not a
// row of teeth; what's in it altogether goes. Triangles across a tear go as well. How many went.
int trim(Mesh* m, const Shape& s, std::vector<uint8_t>* piece, std::vector<P>* rim) {
    piece->resize(m->n());
    for (size_t i = 0; i < m->n(); ++i) (*piece)[i] = uint8_t(s.piece(m->at[i]));
    std::vector<float> e(m->n(), 1.f);
    std::vector<Tri> out;
    out.reserve(m->tris.size());
    if (s.open.empty()) {
        for (const Tri& t : m->tris) {
            const P &a = m->at[t.c[0]], &b = m->at[t.c[1]], &c = m->at[t.c[2]];
            if ((*piece)[t.c[0]] == (*piece)[t.c[1]] && (*piece)[t.c[0]] == (*piece)[t.c[2]] && (s.whole || !s.hole({(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3}))) out.push_back(t);
        }
    } else {
        many(m->n(), [&](size_t i) { e[i] = s.edge(m->at[i]); });
        std::unordered_map<uint32_t, std::pair<float, P>> to;  // how far it has to go at least, and where to
        for (const Tri& t : m->tris) for (uint32_t a : t.c) for (uint32_t b : t.c) {
            if (e[a] >= 0 || e[b] < 0) continue;
            P p = m->at[a], q = m->at[b];
            for (int j = 0; j < 10; ++j) { const P h{(p.x + q.x) / 2, (p.y + q.y) / 2, (p.z + q.z) / 2}; (s.edge(h) < 0 ? p : q) = h; }
            const P& o = m->at[a];
            const float way = (q.x - o.x) * (q.x - o.x) + (q.y - o.y) * (q.y - o.y) + (q.z - o.z) * (q.z - o.z);
            const auto f = to.find(a);
            if (f == to.end() || way < f->second.first) to[a] = {way, q};
        }
        for (auto& f : to) m->moveTo(f.first, f.second.second);
        if (rim) {  // the outermost of what was cut, in 26 places round each opening
            rim->resize(s.open.size() * 26, P{0, 0, -1e9f});
            for (auto& f : to) {
                const P& p = f.second.second;
                const float dz = p.z - s.zc, round = std::atan2(p.x, dz);
                for (size_t o = 0; o < s.open.size(); ++o) {
                    const float a = (p.y - s.open[o].y) / s.open[o].along, b = (round - s.open[o].side) / s.open[o].across;
                    if (std::fabs(a) > 1.4f || std::fabs(b) > 1.4f) continue;
                    P& q = (*rim)[o * 26 + size_t(std::clamp(int((std::atan2(b, a) + 3.1416f) / 6.2832f * 26), 0, 25))];
                    if (q.z < -1e8f || p.x * p.x + dz * dz > q.x * q.x + (q.z - s.zc) * (q.z - s.zc)) q = p;
                }
            }
        }
        for (const Tri& t : m->tris) {
            if (e[t.c[0]] < 0 && e[t.c[1]] < 0 && e[t.c[2]] < 0) continue;
            if (s.hangs(m->at[t.c[0]], m->at[t.c[1]], m->at[t.c[2]])) continue;  // the frame inside isn't cut to the edge: gone as a whole
            out.push_back(t);
        }
    }
    const int gone = int(m->tris.size() - out.size());
    m->tris.swap(out);
    return gone;
}
// Soot, triangle by triangle. Charcoal: black, here and there a little paler; brown and grey only where it ends.
void blacken(Mesh* m, const Shape& s) {
    if (s.open.empty() || m->wide[24] != 4) return;
    static const struct { float from; uint8_t what; } kSoot[] = {{0.46f, 144}, {0.38f, 37}, {0.31f, 19}, {0.24f, 118}, {0.17f, 89}};
    std::vector<int16_t> what(m->tris.size(), -1), taken(m->n(), -1);
    const float k = 3.2f / s.r;
    // The nose is narrower, and a belly may be flatter: their skin is as near the middle as the frame is elsewhere. It faces outwards.
    const auto skin = [&](const P& q, size_t corner) {
        const float dz = q.z - s.zc;
        const bool nose = q.y > s.open[0].y + s.open[0].along - 0.1f * s.r;
        if ((!nose && dz > 0.25f * s.r) || m->wide[4] != 4) return false;
        uint32_t f;
        memcpy(&f, m->field[4].data() + corner * 4, 4);
        const P n = normalOf(f);
        return (nose && n.y > 0.5f) || n.x * q.x + n.z * dz > 0.2f * std::sqrt(q.x * q.x + dz * dz);
    };
    many(m->tris.size(), [&](size_t i) {
        const Tri& t = m->tris[i];
        const P &a = m->at[t.c[0]], &b = m->at[t.c[1]], &c = m->at[t.c[2]], q{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3};
        float v = s.burnt(q);
        if (v > 0.02f && skin(q, t.c[0])) return;
        if (v <= 0.02f) return;
        if (v < 0.9f) v += 0.10f * noise(q.x * 7 * k, q.y * 7 * k, q.z * 7 * k + 5);  // where it ends it's in specks, not in bands
        for (auto& l : kSoot) if (v > l.from) { what[i] = l.what; break; }
    });
    for (size_t i = 0; i < m->tris.size(); ++i) if (what[i] < 0) taken[m->tris[i].c[0]] = m->paint(m->tris[i].c[0]);
    for (size_t i = 0; i < m->tris.size(); ++i) if (what[i] >= 0) paintAs(m, &m->tris[i], uint8_t(what[i]), &taken);
    if (const size_t w = size_t(m->wide[30]))  // the airline's name and colours lie over that, from a picture: not where it's burnt
        many(m->n(), [&](size_t i) { if (s.burnt(m->at[i]) > 0.10f && !skin(m->at[i], i)) memset(m->field[30].data() + i * w, 0, w); });
}
void measure(const Wreck& w, Shape* s) {  // the hull's radius, a bit behind the nose, where no wing is
    const Points* most = nullptr;
    for (auto& c : w.copies) for (auto& q : c->parts) if (!most || q.n > most->n) most = &q;
    std::vector<uint8_t> d;
    std::vector<P> p;
    if (!most || !readPoints(*most, &d, &p)) return;
    s->lo = {1e9f, 1e9f, 1e9f}, s->hi = {-1e9f, -1e9f, -1e9f};
    for (const P& q : p) s->lo = {std::fmin(s->lo.x, q.x), std::fmin(s->lo.y, q.y), std::fmin(s->lo.z, q.z)}, s->hi = {std::fmax(s->hi.x, q.x), std::fmax(s->hi.y, q.y), std::fmax(s->hi.z, q.z)};
    s->len = s->hi.y - s->lo.y, s->half = std::max(s->hi.x, -s->lo.x);
    // A coarse model has hardly a point under the belly there: its middle came out 0.4 m too high, and the opening over the roof instead of in it. So where its sides pass counts as well.
    std::vector<std::pair<P, P>> sides;
    if (std::vector<uint32_t> t(most->triCount); most->n < 10000 && most->tris && t.size() > 8 && peek(most->triData, t.data(), t.size() * 4)) {
        const uint32_t groups = t[0] & 0xFFFF, used = t[2];
        const size_t first = 3 + size_t(groups) * 4, ids = first + t[1];
        const uint16_t* id = reinterpret_cast<const uint16_t*>(t.data() + ids);
        size_t v = 0, n = first;
        if (ids + (size_t(used) + 1) / 2 <= t.size()) for (uint32_t g = 0; g < groups; ++g) {
            const uint32_t h = t[3 + size_t(g) * 4], nv = (h & 127) + 1, nt = (h >> 7 & 127) + 1;
            if (v + nv > used || n + nt > ids) break;
            for (uint32_t i = 0; i < nt; ++i) {
                const uint32_t x = t[n + i], k[3] = {x & 127, x >> 7 & 127, x >> 14 & 127};
                if (k[0] >= nv || k[1] >= nv || k[2] >= nv) continue;
                for (int j = 0; j < 3; ++j) if (const size_t e = id[v + k[j]], f = id[v + k[(j + 1) % 3]]; e < p.size() && f < p.size()) sides.push_back({p[e], p[f]});
            }
            v += nv, n += nt;
        }
    }
    float best = 1e9f;
    for (float a : {0.22f, 0.27f, 0.32f}) {
        float x = 0, lo = 1e9f, hi = -1e9f;
        int n = 0;
        const float y0 = s->lo.y + s->len * (0.5f + a);
        for (const P& q : p) if (std::fabs(q.y - y0) < 0.02f * s->len) x = std::fmax(x, std::fabs(q.x)), lo = std::fmin(lo, q.z), hi = std::fmax(hi, q.z), ++n;
        for (const auto& [q, o] : sides) if ((q.y - y0) * (o.y - y0) < 0) {
            const float k = (y0 - q.y) / (o.y - q.y), z = q.z + k * (o.z - q.z);
            x = std::fmax(x, std::fabs(q.x + k * (o.x - q.x))), lo = std::fmin(lo, z), hi = std::fmax(hi, z), ++n;
        }
        if (n > 20 && x < best) best = x, s->zc = (lo + hi) / 2;
    }
    const float r0 = best > 1e8f ? s->len * 0.045f : best;
    // the windscreen: where the top of the nose rises steepest, behind its tip
    float top[24], steep = 0;
    for (float& t : top) t = -1e9f;
    for (const P& q : p) {
        const int i = int((s->hi.y - q.y) / (0.01f * s->len));
        if (i >= 0 && i < 24 && std::fabs(q.x) < 0.45f * r0) top[i] = std::fmax(top[i], q.z);
    }
    s->glass = {0, s->hi.y - 0.09f * s->len, s->zc + 0.5f * r0};
    for (int i = 3; i < 22; ++i) if (top[i - 1] > -1e8f && top[i + 1] > -1e8f && top[i + 1] - top[i - 1] > steep) steep = top[i + 1] - top[i - 1], s->glass = {0, s->hi.y - (float(i) + 0.5f) * 0.01f * s->len, (top[i - 1] + top[i + 1]) / 2};
    s->r = std::clamp(best > 1e8f ? s->len * 0.045f : best, 0.35f, 4.5f);
    logf("hull: from %u points, %.1f m long, z %.2f to %.2f, widest %.2f, its middle at %.2f", most->n, s->len, s->lo.z, s->hi.z, best > 1e8f ? -1.f : best, s->zc);
    std::srand(unsigned(s->seed * 1000));
    const auto rn = [](float a, float b) { return a + (b - a) * float(rand()) / float(RAND_MAX); };
    const int n = s->heli ? 14 : std::clamp(int(s->len * 0.8f), 16, 60);
    for (int i = 0; i < n; ++i) {
        const float a = rn(-3.14f, 3.14f), big = i < n / 3 ? 1.f : 0.45f;
        s->dents.push_back({rn(s->lo.y, s->hi.y), s->r * std::sin(a), s->r * std::cos(a), s->r * rn(0.7f, 1.4f) * big, s->r * rn(0.25f, 0.5f) * big});
    }
    if (s->whole && !s->heli && s->len > 12) {  // the roof burnt away in two places, a strip of it left between: behind the cockpit, and over the wings
        const float a = s->len * rn(0.070f, 0.085f), b = s->len * rn(0.080f, 0.095f), gap = s->len * rn(0.03f, 0.045f), y0 = std::fmin(s->glass.y - 0.035f * s->len, s->hi.y - 0.12f * s->len) - a;
        s->open.push_back({y0, rn(-0.12f, 0.12f), a, rn(0.42f, 0.48f)});  // above the upper windows
        if (s->len > 30) s->open.push_back({y0 - a - gap - b, rn(-0.12f, 0.12f), b, rn(0.52f, 0.60f)});  // a small jet: only the one
        if (s->pane.y != 0) s->glass = s->pane;  // (only now: the openings stay where they were)
        s->fires.push_back({0, s->glass.y, s->glass.z});
    }
    if (s->flat && s->whole) s->dents.clear();
    if (s->ground > -1e8f) s->ground = std::clamp(s->ground, s->zc - 2.1f * s->r, s->zc - 1.02f * s->r) + 0.06f * s->r;
    if (s->whole && !s->heli) {  // it buckled at the openings' ends and where the tail begins, and at one or two places between
        const float r1 = s->r;
        const auto crease = [&](float y, float deep, float wide) { s->creases.push_back({y, rn(-0.35f, 0.35f), deep * r1 * rn(0.8f, 1.2f), wide * r1 * rn(0.85f, 1.2f)}); };
        s->tailAt = s->lo.y + s->len * rn(0.20f, 0.24f), s->tail = rn(0.10f, 0.15f), s->tailYaw = rn(-0.07f, 0.07f);
        crease(s->tailAt, 0.15f, 0.22f);
        if (s->open.size() < 2) crease(s->lo.y + s->len * rn(0.58f, 0.68f), 0.10f, 0.2f);
        else {
            const Opening &a = s->open[0], &b = s->open[1];
            crease((a.y - a.along + b.y + b.along) / 2, 0.10f, 0.2f), crease(b.y - b.along - 0.9f * r1, 0.12f, 0.22f);
        }
        if (s->flat) s->creases.clear();
        const int low = rn(0, 1) < 0.5f ? 0 : 1;  // one wing more than the other
        for (int i = 0; i < 2; ++i) s->fold[i] = s->half * rn(0.40f, 0.62f), s->foldBy[i] = i == low ? rn(0.26f, 0.40f) : rn(0.10f, 0.2f);
    }
    if (s->wing != 0) {
        float y = 0, low = 1e9f;
        int k = 0;
        for (const P& q : p) if (std::fabs(q.x * s->wing - s->wingCut) < 0.05f * s->half && q.y > s->lo.y + 0.22f * s->len) y += q.y, ++k;
        if (k < 8) { s->wing = 0; return; }
        s->wingAt = {s->wing * s->wingCut, y / float(k), 0};
        for (const P& q : p) if (s->piece(q) == 3) low = std::fmin(low, s->bend(q, 0).z);
        s->wingBy.z = std::clamp(s->wingGround - low, -0.16f * s->len, 0.03f * s->len);
    }
}
size_t room4(size_t n) { return (n + 0x1FF) / 0x100 * 0x100; }
bool g_keepFar = true;
bool g_ownScale = true, g_boneless = true;
int g_skip[2] = {-1, -1}, g_family = 0;  // for looking: these kinds of parts aren't made anew
// Whether these points lie within the scale a part of the game's has.
template <class I> bool holds(const Points& q, const std::vector<I>& ids, const std::vector<P>& p) {
    uint32_t o = 0;
    float lo[3], step[3];
    if (!peek(q.data + 0x6C, &o, 4) || !peek(q.data + 0x60, lo, 12) || !peek(q.data + 0x70, step, 12)) return false;
    const Order r = orderOf(o);
    const float full[3] = {float(0xFFFFFF), float(0xFFFFFF), float(0xFFFF)};
    for (const auto i : ids) {
        const float x[3] = {p[i].x, p[i].y, p[i].z};
        float y[3];
        y[r.x] = x[0], y[r.y] = x[1], y[r.z] = x[2];
        for (int k = 0; k < 3; ++k) if (!(step[k] > 0) || y[k] < lo[k] - 0.002f || y[k] > lo[k] + step[k] * full[k] + 0.002f) return false;
    }
    return !ids.empty();
}
int g_keep = 0;  // for looking: 1 the points stay the game's, 2 their view, 4 the triangles, 8 their view; 16 nothing cut, 32 nothing bent
void makeOne(Wreck* w) {
    if (!w->more) g_family = 0;
    const double t0 = now();
    for (uint64_t f : w->shape.pit || w->shape.ceiling ? w->infos : w->files) {
        auto c = std::make_unique<Copy>();
        if (!walk(f, c.get())) continue;
#ifdef LAB
        c->first = c->blocks;
#endif
        w->copies.push_back(std::move(c));
    }
    if (w->copies.empty()) { logf("wreck: none of %zu models can be read", w->files.size()); w->state = -1; return; }
    if (!w->more && !w->known) {
        measure(*w, &w->shape);
        Shape& s = w->shape;
        if (s.firstAt < 1e8f && s.open.size() == 2) s.next = s.open, s.open = {s.next[std::fabs(s.next[1].y - s.firstAt) < std::fabs(s.next[0].y - s.firstAt)]};
    }
    w->planned = true;
    // What each part becomes, first in our own memory.
    struct Made { Points* q; std::vector<uint8_t> data; std::vector<uint32_t> tri; };
    std::vector<Made> made;
    CageSums cage;
    if (!w->shape.pit && !w->shape.ceiling) for (auto& c : w->copies) for (Points& q : c->parts) {
        const uint8_t* f = c->blocks[q.form].second.data();
        uint32_t off;
        memcpy(&off, f + 4 * 33, 4);
        std::vector<uint8_t> d;
        std::vector<P> p;
        if (f[0xD0 + 33] == 8 && f[0x104 + 33] == 16 && readPoints(q, &d, &p) && size_t(off) + p.size() * 8 <= d.size()) addTo(&cage, p, d.data() + off);
    }
    for (auto& c : w->copies) {
        std::map<std::vector<uint64_t>, std::vector<Points*>> kin;  // parts of a shape with one paint job and the same fields
        size_t most = 0;
        for (Points& q : c->parts) if (q.lod == 0) most += q.n;
        for (Points& q : c->parts) {
            const uint8_t* f = c->blocks[q.form].second.data();
            std::vector<uint64_t> key{q.shape, q.mat, q.tris ? 0 : q.part};
            for (int k = 1; k < 52; ++k) key.push_back(f[0xD0 + k] ? k >= 28 && k < 34 && (f[0x104 + k] == 38 || f[0x104 + k] == 16) ? 1u : k == 20 && (f[0x104 + k] == 30 || f[0x104 + k] == 12) ? 1u : f[0x104 + k] : 0u);
            kin[key].push_back(&q);
        }
        if (w->shape.ceiling) {  // its triangles stay where they are in the list; the ones that are gone have no size
            const Shape& s = w->shape;
            for (Points& q : c->parts) {
                if (!q.tris) continue;
                std::vector<uint8_t> d;
                std::vector<P> p;
                std::vector<uint32_t> t(q.triCount);
                if (!readPoints(q, &d, &p) || !peek(q.triData, t.data(), t.size() * 4) || t.size() < 8) continue;
                for (P& v : p) v = {s.in[3].x + v.x * s.in[0].x + v.y * s.in[1].x + v.z * s.in[2].x, s.in[3].y + v.x * s.in[0].y + v.y * s.in[1].y + v.z * s.in[2].y, s.in[3].z + v.x * s.in[0].z + v.y * s.in[1].z + v.z * s.in[2].z};
                const uint32_t groups = t[0] & 0xFFFF, used = t[2];
                const size_t first = 3 + size_t(groups) * 4, ids = first + t[1];
                if (!groups || ids + (used + 1) / 2 > t.size()) continue;
                const uint16_t* id = reinterpret_cast<const uint16_t*>(t.data() + ids);
                size_t v = 0, n = first;
                int gone = 0;
                for (uint32_t g = 0; g < groups; ++g) {
                    const uint32_t h = t[3 + size_t(g) * 4], nv = (h & 127) + 1, nt = (h >> 7 & 127) + 1;
                    if (v + nv > used || n + nt > ids) break;
                    for (uint32_t i = 0; i < nt; ++i) {
                        uint32_t& x = t[n + i];
                        const uint32_t k[3] = {x & 127, x >> 7 & 127, x >> 14 & 127};
                        if (k[0] >= nv || k[1] >= nv || k[2] >= nv || id[v + k[0]] >= p.size() || id[v + k[1]] >= p.size() || id[v + k[2]] >= p.size()) continue;
                        const P &a = p[id[v + k[0]]], &b = p[id[v + k[1]]], &e = p[id[v + k[2]]], m{(a.x + b.x + e.x) / 3, (a.y + b.y + e.y) / 3, (a.z + b.z + e.z) / 3};
                        const float top = std::fmax(a.z, std::fmax(b.z, e.z));
                        if (top < s.zc + 0.8f * s.r) continue;
                        const float up = std::fmax(0.1f, m.z - s.zc), l = s.r / std::sqrt(m.x * m.x + up * up);
                        if (s.edge({m.x * l, m.y, s.zc + up * l}) > 0.5f && !s.hangs(a, b, e)) continue;
                        x = (x & ~0x1FFFFFu) | k[0] | k[0] << 7 | k[0] << 14, ++gone;
                    }
                    v += nv, n += nt;
                }
                if (gone) w->gone += gone, made.push_back({&q, {}, std::move(t)});
            }
            continue;
        }
        // Some small parts (panels and lamps of the cockpit) share one scale of their points. Made anew they're drawn many metres long, all along the cabin; why isn't known.
        // They stay as the game has them.
        std::map<std::array<uint32_t, 6>, int> scales;
        const auto scale = [](const Points& q) { std::array<uint32_t, 6> k{}; peek(q.data + 0x60, k.data(), 12), peek(q.data + 0x70, k.data() + 3, 12); return k; };
        if (!w->shape.pit) for (Points& q : c->parts) ++scales[scale(q)];
        int bare = 0, kept = 0, same2 = 0, other2 = 0;
        for (auto& family : kin) {
            if (Points* q = family.second[0]; family.second.size() == 1 && q->n < 2000 && !w->shape.pit && scales[scale(*q)] > 1) {
                std::vector<uint8_t> d;
                std::vector<P> p;
                float z = 0;
                if (readPoints(*q, &d, &p)) for (const P& e : p) z += e.z / float(p.size());
                P mid{}; for (const P& e : p) mid.x += e.x / float(p.size()), mid.y += e.y / float(p.size()), mid.z += e.z / float(p.size());
                if (q->tris && w->shape.whole && z > w->shape.zc && (!w->shape.flat || (!w->shape.open.empty() && w->shape.edge(mid) < 0.15f * w->shape.r))) memset(c->blocks[q->list].second.data() + 8, 0, 4);  // up there they'd hang over the dents: not drawn
                continue;
            }
            const std::vector<Points*>& parts = family.second;
#ifdef LAB
            if (!w->shape.pit) {
                const int no = g_family++;
                const uint8_t* f = c->blocks[parts[0]->form].second.data();
                std::string l;
                for (int k = 0; k < 52; ++k) if (f[0xD0 + k]) l += " " + std::to_string(k) + ":" + std::to_string(f[0xD0 + k]) + "/" + std::to_string(f[0x104 + k]);
                size_t n2 = 0; for (const Points* q : parts) n2 += q->n;
                std::vector<uint8_t> d; std::vector<P> p; P lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                if (readPoints(*parts[0], &d, &p)) for (const P& e : p) lo.x = std::fmin(lo.x, e.x), lo.y = std::fmin(lo.y, e.y), lo.z = std::fmin(lo.z, e.z), hi.x = std::fmax(hi.x, e.x), hi.y = std::fmax(hi.y, e.y), hi.z = std::fmax(hi.z, e.z);
                logf("FAM %d: copy %d, lod %d, mat %u, %zu parts, %zu points, %.1f..%.1f %.1f..%.1f %.1f..%.1f, fields%s%s", no, int(&c - &w->copies[0]), parts[0]->lod, parts[0]->mat, parts.size(), n2, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z, l.c_str(), no >= g_skip[0] && no <= g_skip[1] ? " SKIPPED" : "");
                if (d.size() >= 0x80 && (no == 13 || no == 14 || no == 15 || no == 16 || no == 9)) {
                    std::string h, o2; char b[24];
                    for (int j = 0; j < 32; ++j) { uint32_t v; memcpy(&v, d.data() + 4 * j, 4); snprintf(b, sizeof b, " %d:%X/%02X", j, v >> 7, v & 127); h += b; }
                    for (int k = 0; k < 52; ++k) { uint32_t v; memcpy(&v, f + 4 * k, 4); if (v || f[0xD0 + k]) { snprintf(b, sizeof b, " %d:%X", k, v); o2 += b; } }
                    logf("HEAD %d: size %zX, points %u:%s", no, d.size(), parts[0]->n, h.c_str()), logf("OFFS %d:%s", no, o2.c_str());
                }
                if (no >= g_skip[0] && no <= g_skip[1]) continue;
            }
#endif
            if (!parts[0]->tris) { if (g_tell) logf("left: part %u lod %d has no triangles' view (%d points)", parts[0]->mat, parts[0]->lod, int(parts[0]->n)); continue; }
            // Parts whose points name no bone (field 20: the lining of the cabin, window frames, doors) are drawn from somewhere else as well: with new points they became long black spikes
            // that grew and shrank. So their points stay the game's, and only the triangles over an opening lose their size, in place.
            if (const Shape& s = w->shape; g_boneless && s.flat && s.whole && !s.pit && !c->blocks[parts[0]->form].second[0xD0 + 20]) {
                for (Points* q : parts) {
                    std::vector<uint8_t> d;
                    std::vector<P> p;
                    std::vector<uint32_t> t(q->triCount);
                    if (s.open.empty() || !readPoints(*q, &d, &p) || !peek(q->triData, t.data(), t.size() * 4) || t.size() < 8) continue;
                    const uint32_t groups = t[0] & 0xFFFF, used = t[2];
                    const size_t first = 3 + size_t(groups) * 4, ids = first + t[1];
                    if (!groups || ids + (used + 1) / 2 > t.size()) continue;
                    const uint16_t* id = reinterpret_cast<const uint16_t*>(t.data() + ids);
                    size_t v = 0, n = first;
                    int gone = 0;
                    for (uint32_t g = 0; g < groups; ++g) {
                        const uint32_t h = t[3 + size_t(g) * 4], nv = (h & 127) + 1, nt = (h >> 7 & 127) + 1;
                        if (v + nv > used || n + nt > ids) break;
                        for (uint32_t i = 0; i < nt; ++i) {
                            uint32_t& x = t[n + i];
                            const uint32_t k[3] = {x & 127, x >> 7 & 127, x >> 14 & 127};
                            if (k[0] >= nv || k[1] >= nv || k[2] >= nv || id[v + k[0]] >= p.size() || id[v + k[1]] >= p.size() || id[v + k[2]] >= p.size()) continue;
                            bool over = false;
                            const P &a = p[id[v + k[0]]], &b = p[id[v + k[1]]], &e = p[id[v + k[2]]], m{(a.x + b.x + e.x) / 3, (a.y + b.y + e.y) / 3, (a.z + b.z + e.z) / 3};
                            for (const P& u : {a, b, e, m}) {
                                const float up = u.z - s.zc;
                                if (up < 0.3f * s.r) continue;
                                const float l = s.r / std::sqrt(u.x * u.x + up * up);
                                over |= s.edge({u.x * l, u.y, s.zc + up * l}) < 0.f;
                            }
                            if (over) x = (x & ~0x1FFFFFu) | k[0] | k[0] << 7 | k[0] << 14, ++gone;
                        }
                        v += nv, n += nt;
                    }
                    if (gone) w->gone += gone, made.push_back({q, {}, std::move(t)});
                }
                ++bare;
                continue;
            }
            // Nothing is bent in a hull that stays whole, so what lies away from the openings has no need to be made anew: it stays the game's. (Some of the cockpit's window frames, made
            // anew, were drawn as long black spikes for a frame now and then.)
            if (const Shape& s = w->shape; g_keepFar && s.flat && s.whole && !s.pit && !s.open.empty()) {
                bool near2 = false;
                size_t all2 = 0;
                for (const Points* q : parts) all2 += q->n;
                P lo2{1e9f, 1e9f, -1e9f}, hi2{-1e9f, -1e9f, -1e9f};
                if (all2 > 6000) near2 = true;
                else for (const Points* q : parts) {
                    std::vector<uint8_t> d;
                    std::vector<P> p;
                    if (!readPoints(*q, &d, &p)) { near2 = true; break; }
                    for (const P& e : p) near2 |= s.edge(e) < 0.6f || s.burnt(e) > 0.05f, lo2.y = std::fmin(lo2.y, e.y), hi2.y = std::fmax(hi2.y, e.y), hi2.z = std::fmax(hi2.z, e.z);
                }
                for (const Opening& o : s.open) near2 |= hi2.z > s.zc + 0.5f * s.r && lo2.y < o.y + o.along && hi2.y > o.y - o.along;
                if (!near2) { ++kept; continue; }
            }
            const float by = (most < 30000 && !w->shape.pit ? 2.6f : 1.f) * (parts[0]->lod == 0 ? 1.f : parts[0]->lod == 1 ? 2.2f : 5.f);  // coarser models for farther away
            for (float coarse = 1; coarse < 9; coarse *= 1.3f) {  // too much for the room there is: again, coarser
                Mesh m;
                std::vector<uint8_t> head;
                uint32_t off0[52] = {};
                bool good = true;
                for (Points* q : parts) {
                    const uint8_t* f = c->blocks[q->form].second.data();
                    for (int k = 0; k < 52; ++k) if (f[0xD0 + k] > m.wide[k]) m.wide[k] = f[0xD0 + k], m.format[k] = f[0x104 + k];
                }
                for (Points* q : parts) {
                    std::vector<uint8_t> d;
                    std::vector<P> p;
                    std::vector<uint32_t> t(q->triCount);
                    const uint8_t* f = c->blocks[q->form].second.data();
                    uint32_t off[52];
                    memcpy(off, f, sizeof off);
                    const uint32_t from = uint32_t(m.n());
                    if (!readPoints(*q, &d, &p) || !peek(q->triData, t.data(), t.size() * 4) || !triangles(t, q->n, &m.tris, from)) { good = false; break; }
                    if (head.empty()) head.assign(d.begin(), d.begin() + 0x80), memcpy(off0, off, sizeof off);
                    m.at.insert(m.at.end(), p.begin(), p.end());
#ifdef LAB
                    if (g_tell && coarse == 1 && q->lod == 0) {
                        std::string l;
                        for (int k = 0; k < 52; ++k) if (f[0xD0 + k]) l += " " + std::to_string(k) + ":" + std::to_string(f[0xD0 + k]) + "/" + std::to_string(f[0x104 + k]);
                        logf("FIELDS mat %u part %u, %u points:%s", q->mat, q->part, q->n, l.c_str());
                        if (f[0xD0 + 24] == 4 && q->n > 20000) {
                            std::map<uint32_t, int> by2;
                            std::map<uint32_t, std::string> ex;
                            for (uint32_t i = 0; i < q->n; ++i) {
                                uint32_t v24; memcpy(&v24, d.data() + off[24] + i * 4, 4);
                                const uint32_t key2 = v24 >> 24;
                                if (!by2[key2]++ ) { std::string e; for (int k = 20; k < 52; ++k) if (f[0xD0 + k]) { char h[40]; e += " " + std::to_string(k) + "="; for (int b2 = 0; b2 < f[0xD0 + k]; ++b2) snprintf(h, sizeof h, "%02X", d[off[k] + i * f[0xD0 + k] + size_t(b2)]), e += h; } char z[80]; snprintf(z, sizeof z, " at %.1f %.1f %.1f", p[i].x, p[i].y, p[i].z); ex[key2] = e + z; }
                            }
                            for (auto& e : by2) logf("  paint %u: %d points, one:%s", e.first, e.second, ex[e.first].c_str());
                        }
                    }
#endif
                    for (int k = 1; k < 52; ++k) if (m.wide[k]) {
                        const size_t n = m.field[k].size(), a = size_t(m.wide[k]);
                        m.field[k].resize(n + a * q->n);
                        if (f[0xD0 + k] == a) memcpy(m.field[k].data() + n, d.data() + off[k], a * q->n);
                        else if (k == 20) for (size_t i = 0; i < size_t(q->n) * 4; ++i) { const uint16_t h = d[off[k] + i]; memcpy(m.field[k].data() + n + i * 2, &h, 2); }
                        else for (size_t i = 0; i < size_t(q->n) * 2; ++i) { uint16_t h; memcpy(&h, d.data() + off[k] + i * 2, 2); const float v = float(int16_t(h)) / 8192.f; memcpy(m.field[k].data() + n + i * 4, &v, 4); }
                    }
                }
                if (!good) break;
                const Shape& s = w->shape;
                const bool look = m.wide[4] == 4 && (m.wide[24] == 4 || s.pit);
#ifdef LAB
                if (g_tell == 9 && !s.pit && m.wide[9] == 4 && m.n() > 2000 && parts[0]->lod == 0) {
                    char nm[80]; snprintf(nm, sizeof nm, "mods\\skin-%d-%u-%zu.bin", int(&c - &w->copies[0]), parts[0]->mat, m.n());
                    if (FILE* o = fopen(nm, "wb")) {
                        for (size_t i = 0; i < m.n(); ++i) { fwrite(&m.at[i], 12, 1, o), fwrite(m.field[4].data() + i * 4, 4, 1, o), fwrite(m.field[9].data() + i * 4, 4, 1, o); uint32_t z = 0; if (m.wide[25] == 4) memcpy(&z, m.field[25].data() + i * 4, 4); fwrite(&z, 4, 1, o); for (int k = 28; k < 34; ++k) { uint8_t e[8] = {}; if (m.wide[k] && m.wide[k] <= 8) memcpy(e, m.field[k].data() + i * size_t(m.wide[k]), size_t(m.wide[k])); fwrite(e, 8, 1, o); } }
                        { const uint32_t end = 0xFFFFFFFF; for (int j = 0; j < 18; ++j) fwrite(&end, 4, 1, o); for (const Tri& t : m.tris) fwrite(t.c, 12, 1, o); }
                        fclose(o); logf("SKIN: %s", nm);
                    } else logf("SKIN: can't write %s", nm);
                }
#endif
#ifdef LAB
                if (g_tell && s.pit) { std::string l; for (int k = 0; k < 52; ++k) if (m.wide[k]) l += " " + std::to_string(k) + ":" + std::to_string(m.wide[k]) + "/" + std::to_string(m.format[k]); logf("PIT lod %d mat %u: %zu points, %zu triangles, by %.1f, fields%s", parts[0]->lod, parts[0]->mat, m.n(), m.tris.size(), by * coarse, l.c_str()); if (m.wide[4] == 4) { uint32_t f; memcpy(&f, m.field[4].data(), 4); const P n = facing(f, m.format[4]); logf("PIT faces %.2f %.2f %.2f (%08X)", n.x, n.y, n.z, f); } }
#endif
                const double t1 = now();
                std::vector<uint8_t> piece(m.n(), 0);
                int gone = 0;
                if (!s.pit) m.learnCage(cage);
                if (look && !(g_keep & 64)) refine(&m, [&](const P& p) { return s.fine(p, by * coarse); }, 65000 * parts.size());
                if (m.n() >= 64000 * parts.size() && coarse < 6) continue;
                if (!(g_keep & 16) && !s.pit) gone = trim(&m, s, &piece, !w->more && !parts[0]->lod && (!w->known || w->waits) ? &w->shape.rim : nullptr);
                if (look && !(g_keep & 128) && !s.pit) blacken(&m, s);
                while (piece.size() < m.n()) piece.push_back(uint8_t(s.piece(m.at[piece.size()])));
                const double t2 = now();
                std::vector<P> now3 = m.at;
                if (!(g_keep & 32) && (s.pit || !s.flat || !s.whole)) many(m.n(), [&](size_t i) {  // (a hull that keeps its shape: nothing to do)
                    const P o = m.at[i], p = now3[i] = s.bend(o, piece[i]);
                    if (m.wide[4] != 4) return;
                    // the way it faces now: two short steps along it, bent as well
                    uint32_t f;
                    memcpy(&f, m.field[4].data() + i * 4, 4);
                    const P n = facing(f, m.format[4]), u = std::fabs(n.z) < 0.8f ? P{-n.y, n.x, 0} : P{0, -n.z, n.y};
                    const float l = 0.05f / std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
                    const P a{u.x * l, u.y * l, u.z * l}, b{n.y * a.z - n.z * a.y, n.z * a.x - n.x * a.z, n.x * a.y - n.y * a.x};
                    const P x = s.bend({o.x + a.x, o.y + a.y, o.z + a.z}, piece[i]), y = s.bend({o.x + b.x, o.y + b.y, o.z + b.z}, piece[i]);
                    const P e{x.x - p.x, x.y - p.y, x.z - p.z}, g{y.x - p.x, y.y - p.y, y.z - p.z};
                    f = faced(f, m.format[4], {e.y * g.z - e.z * g.y, e.z * g.x - e.x * g.z, e.x * g.y - e.y * g.x});
                    memcpy(m.field[4].data() + i * 4, &f, 4);
                });
                const double t3 = now();
                if (g_look == 1 && look) for (size_t i = 0; i < m.tris.size(); ++i) {  // to see which piece of the list isn't drawn: 6 stripes over all of it
                    static const uint8_t kSee[] = {12, 68, 144, 131, 31, 52};
                    m.field[24][m.tris[i].c[0] * 4 + 3] = kSee[i * 6 / m.tris.size()];
                }
                std::vector<Chunk> all = chunks(m, now3);
                if (g_tell && m.n() > 3000) logf("  lod %d paint job %u: %zu parts, %zu points, %zu triangles in %zu pieces (%.1f); fine %.0f, bent %.0f, packed %.0f ms", parts[0]->lod, parts[0]->mat, parts.size(), m.n(), m.tris.size(), all.size(), coarse, (t2 - t1) * 1000, (t3 - t2) * 1000, (now() - t3) * 1000);
                if (all.size() > parts.size()) continue;
                w->gone += gone, w->points += int(m.n());
                while (all.size() < parts.size()) {  // nothing left for it: one triangle without any size
                    Mesh none = m;
                    none.tris = {{{0, 0, 0}}};
                    all.push_back(chunks(none, now3)[0]);
                }
                // Each goes where the game's own scale of points holds it, if it can: see below.
                if (g_ownScale && parts.size() > 1) for (size_t i = 0; i < all.size(); ++i) if (!holds(*parts[i], all[i].old, now3)) for (size_t j = i + 1; j < all.size(); ++j) if (holds(*parts[i], all[j].old, now3)) { std::swap(all[i], all[j]); break; }
                for (size_t i = 0; i < parts.size(); ++i) {
                    Points* q = parts[i];
                    const Chunk& h = all[i];
                    Made one{q, head, h.tri};
                    std::vector<uint8_t>& form = c->blocks[q->form].second;
                    uint32_t off[52] = {}, words[24], stride = 0;
                    const uint32_t n = uint32_t(h.old.size());
                    memcpy(words, head.data(), sizeof words);
                    size_t to = 0x80;
                    for (int k = 0; k < 52; ++k) {
                        const size_t a = k ? size_t(m.wide[k]) : 8;
                        if (!a) { memcpy(&off[k], form.data() + 4 * k, 4); continue; }
                        off[k] = uint32_t(to), stride += uint32_t(a);
                        one.data.resize((to + a * n + 3) & ~size_t(3));
                        if (k) for (uint32_t v = 0; v < n; ++v) memcpy(one.data.data() + to + v * a, m.field[k].data() + h.old[v] * a, a);
                        to = one.data.size();
                    }
                    uint32_t was[24];
                    memcpy(was, head.data(), sizeof was);
                    for (int j = 0; j < 23; ++j) for (int k = 0; k < 52; ++k) if (was[j] && (k ? m.wide[k] : 8) && was[j] >> 7 == off0[k]) { words[j] = off[k] << 7 | (m.format[k] == 16 ? 0x42 : m.format[k] == 12 ? 0x4A : was[j] & 127); break; }
                    memcpy(one.data.data(), words, sizeof words);
                    // the places: 24 + 24 + 16 bits
                    uint32_t o;
                    memcpy(&o, head.data() + 0x6C, 4);
                    const Order r = orderOf(o);
                    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, step[3];
                    const float full[3] = {float(0xFFFFFF), float(0xFFFFFF), float(0xFFFF)};
                    const auto turned = [&](uint32_t v, float* x) { const P& p = now3[h.old[v]]; x[r.x] = p.x, x[r.y] = p.y, x[r.z] = p.z; };
                    for (uint32_t v = 0; v < n; ++v) { float x[3]; turned(v, x); for (int k = 0; k < 3; ++k) lo[k] = std::fmin(lo[k], x[k]), hi[k] = std::fmax(hi[k], x[k]); }
                    for (int k = 0; k < 3; ++k) step[k] = std::fmax(hi[k] - lo[k], 1e-4f) / (full[k] - 2);
                    // The card now and then reads the new points by the old scale, for a frame (or all the time, those that share one): long black spikes. Nothing is bent any more, so
                    // mostly all of it lies within what the part had: then it keeps its scale, and it doesn't matter which one is read.
                    if (g_ownScale && at<uint32_t>(q->data + 0x6C) == o && holds(*q, h.old, now3)) peek(q->data + 0x60, lo, 12), peek(q->data + 0x70, step, 12), ++same2; else ++other2;
                    memcpy(one.data.data() + 0x60, lo, 12), memcpy(one.data.data() + 0x70, step, 12);
                    for (uint32_t v = 0; v < n; ++v) {
                        float x[3];
                        turned(v, x);
                        uint32_t u[3];
                        for (int k = 0; k < 3; ++k) u[k] = uint32_t(std::clamp((x[k] - lo[k]) / step[k] + 0.5f, 0.f, full[k]));
                        const uint32_t a[2] = {u[0] << 8 | (u[1] & 0xFF), u[1] >> 8 | u[2] << 16};
                        memcpy(one.data.data() + 0x80 + size_t(v) * 8, a, 8);
                    }
                    // and how many of all that there are
                    memcpy(form.data(), off, sizeof off);
                    for (int k = 1; k < 52; ++k) form[0xD0 + k] = uint8_t(m.wide[k]), form[0x104 + k] = m.wide[k] ? uint8_t(m.format[k]) : form[0x104 + k];
                    const auto word = [&](uint64_t block, int k, uint32_t v) { memcpy(c->blocks[block].second.data() + k, &v, 4); };
                    word(q->form, 0x138, n << 10 | stride << 2 | 1);
                    word(q->buffer, 8, uint32_t(one.data.size() / 4));
                    word(q->tris, 8, uint32_t(h.tri.size()));
                    word(q->list, 8, h.groups | h.tris << 16);
                    uint32_t last;
                    memcpy(&last, c->blocks[q->list].second.data() + 0xC, 4);
                    word(q->list, 0xC, (last & 0x800000FFu) | h.ids << 8);
                    q->size = one.data.size(), q->triCount = uint32_t(h.tri.size());
                    made.push_back(std::move(one));
                }
                break;
            }
        }
        if (same2 + other2) logf("wreck: %d parts keep the game's scale, %d have one of their own", same2, other2);
        if (bare) logf("wreck: %d kinds of parts without bones keep the game's points", bare);
        if (kept) logf("wreck: %d kinds of parts away from the openings stay the game's", kept);
    }
    if (w->shape.ceiling && made.empty()) { w->state = -1; return; }
    size_t all = 0x100;
    for (Made& m : made) all += room4(m.data.size()) + room4(m.tri.size() * 4);
    if (made.empty() || all > (200u << 20) || cardMemory(all, &w->card) < 0 || !w->card.at || !w->card.gpu) { logf("wreck: %.0f MB were too much", double(all) / 1048576); w->state = -1; return; }
    w->bytes = all;  // the last word is the mark
    if (!viewList(uint32_t(made.size()) * 2, ptr(made[0].q->tris ? made[0].q->tris + 0x58 : 0), &w->views)) { logf("wreck: no places for %zu views", made.size() * 2); w->state = -1; return; }
    for (auto& c : w->copies) {
        size_t room = 0;
        for (auto& b : c->blocks) room += b.second.second.size() + 0x40;
        c->room.assign(room + 64, 0);
        uint64_t a = (reinterpret_cast<uint64_t>(c->room.data()) + 31) & ~31ull;
        for (auto& b : c->blocks) b.second.first = a, a += (b.second.second.size() + 0x2F) & ~15ull;
        for (auto& b : c->blocks)  // what points at something copied points at the copy
            for (size_t k = 0; k + 8 <= b.second.second.size(); k += 8) {
                uint64_t v;
                memcpy(&v, b.second.second.data() + k, 8);
                auto it = c->blocks.upper_bound(v);
                if (it == c->blocks.begin()) continue;
                --it;
                // into the middle of one as well (a buffer points at a piece of itself), but not of the long lists: they're read further than they go
                if (v != it->first && (it->second.second.size() >= 0xC00 || v >= it->first + it->second.second.size())) continue;
                v = it->second.first + (v - it->first);
                memcpy(b.second.second.data() + k, &v, 8);
            }
    }
    size_t to = 0;
    for (Made& m : made) {
        if (!m.data.empty()) memcpy(static_cast<uint8_t*>(w->card.at) + to, m.data.data(), m.data.size()), m.q->toPoints = to, to += room4(m.data.size());
        if (!m.tri.empty()) memcpy(static_cast<uint8_t*>(w->card.at) + to, m.tri.data(), m.tri.size() * 4), m.q->toTris = to, to += room4(m.tri.size() * 4);
    }
    memcpy(static_cast<uint8_t*>(w->card.at) + w->bytes - 4, &kMark, 4);
    unmap(w->card);
    if (!intoTheCard(&w->card, w->bytes, &w->later)) { w->state = -1; return; }
    for (auto& c : w->copies) {
        const auto set = [&](uint64_t block, int k, uint64_t v) { memcpy(c->blocks[block].second.data() + k, &v, 8); };
        for (const Points& q : c->parts) {
            if (q.toPoints != SIZE_MAX) {
                if (!(g_keep & 1)) set(q.buffer, 0x38, w->card.gpu + q.toPoints);
                if (q.list && !(g_keep & 2)) if (const uint64_t h = view(&w->views, w->card, q.toPoints, q.size & ~3ull, 0)) set(q.list, 0x38, h);
            }
            if (q.toTris != SIZE_MAX) {
                if (!(g_keep & 4)) set(q.tris, 0x38, w->card.gpu + q.toTris);
                if (g_keep & 8) continue;
                if (const uint64_t h = view(&w->views, w->card, q.toTris, size_t(q.triCount) * 4, g_viewKind)) set(q.tris, 0x58, h);
            }
        }
        for (auto& b : c->blocks) memcpy(reinterpret_cast<void*>(b.second.first), b.second.second.data(), b.second.second.size());
        c->newFile = c->file ? c->blocks[c->file].first : 0, c->newModel = c->blocks[c->model].first;
    }
    w->ms = (now() - t0) * 1000;
    w->state = 1;
}

// ---- What the rest calls (all on the script's thread) ----
// The finest model (slots +0x18, +0x90; the next one is at +0x20) is left alone: bent, on an aircraft that has blown up, it makes the graphics driver give up. The
// next one takes its places, as the game does it itself until the finest is loaded.
int g_finest = 0;  // 1: the finest is bent as well
uint64_t finest(uint64_t info) {
    if (g_finest) return 0;
    const uint64_t a = ptr(info + 0x18), b = ptr(info + 0x20); return is(a, kFile) && is(b, kFile) && a != b ? a : 0; }
// The parts it's drawn with: the game fills that list as it comes near, so it's read again and again.
void gather(uint64_t draw, std::vector<uint64_t>* infos) {
    const uint32_t n = at<uint32_t>(draw + 0x384);
    const uint64_t list = ptr(draw + 0x388);
    for (uint32_t i = 0; i < n && i < 256; ++i) {
        const uint64_t in = ptr(list + 0x18 * i + 0x10);
        if (is(in, kInfo) && std::find(infos->begin(), infos->end(), in) == infos->end()) infos->push_back(in);
    }
}
std::mutex g_oneAtATime;
std::atomic<int> g_frame{0};  // frames so far
int g_calm = 40;  // so many frames, too, a model has to have been the same: with 8 frames a second a second and a bit is far too short
// What the game has only just loaded isn't finished: copied then, the card trips over it (0x887A0020, some aircraft later). So a model has to have been the same for a while.
constexpr size_t kListEnd = 0x2900;  // the long lists are read farther than they go (up to 0x2860 seen): what lies behind them is somebody else's and changes all the time
bool finished(Wreck* w) {
    std::map<uint64_t, std::pair<uint64_t, std::vector<uint8_t>>> before;
    double since = now();
    int from = g_frame;
    for (const double end = now() + 25; now() < end; Sleep(250)) {
        std::vector<uint64_t> files;
        const auto file = [&](uint64_t f) { if (is(f, kFile) && std::find(files.begin(), files.end(), f) == files.end()) files.push_back(f); };
        if (!w->waits) gather(w->draw, &w->infos);  // just made, it had none yet: only the coarse model was found then
        if (w->waits) files = w->files;  // the one with every opening: the lists have ours in them by then, so only what it's copied from
        else {
            for (uint64_t in : w->infos) for (int k = 0x18; k < 0x2C0; k += 8) if (const uint64_t f = ptr(in + k); f != finest(in)) file(f);
            file(ptr(w->draw + 0x140));
        }
        std::map<uint64_t, std::pair<uint64_t, std::vector<uint8_t>>> all;
        bool good = !files.empty();
        for (uint64_t f : files) { Copy c; good = walk(f, &c) && good; all.insert(c.blocks.begin(), c.blocks.end()); }
        for (auto& b : all) if (b.second.second.size() > kListEnd) b.second.second.resize(kListEnd);
        if (g_tell) {
            int other = 0, bytes = 0; uint64_t one = 0; int at1 = -1, size1 = 0;
            for (auto& b : all) if (const auto it = before.find(b.first); it == before.end()) ++other; else if (it->second.second != b.second.second) for (size_t i = 0; i < std::min(b.second.second.size(), it->second.second.size()); ++i) if (b.second.second[i] != it->second.second[i]) { if (!bytes++) one = b.first, at1 = int(i), size1 = int(b.second.second.size()); }
            logf("WAIT: %zu files %s, good %d, %zu blocks, %d new, %d bytes other, first in %llX of %d at %X", files.size(), files != w->files ? "others" : "same", good, all.size(), other, bytes, one, size1, at1);
        }
        if (!good || files != w->files || all != before) since = now(), from = g_frame, w->files = files, before.swap(all);
        else if (now() - since > 1.2 && g_frame - from >= g_calm) return true;
    }
    return false;
}
void make(Wreck* w) {  // on a thread of its own; hulls, ceilings and craters one after the other
    if ((!w->more || w->waits) && !w->shape.pit && !w->shape.ceiling && !finished(w)) { logf("wreck: its models never got finished"); w->state = -1; return; }
    std::unique_lock<std::mutex> l(g_oneAtATime, std::defer_lock);
    if (!w->shape.pit) l.lock();  // squares of the map are small, and wait for nobody
    try { makeOne(w); } catch (const std::exception& e) { logf("wreck: couldn't be made: %s", e.what()), w->state = -1; }
}
// The new hull of one is made, but not shown until it's told: a burst has to be over it by then. Half a minute at most.
std::vector<std::pair<Entity, double>> g_back;
void letSee(const Entity& v) { for (size_t i = g_back.size(); i-- > 0;) if (same(g_back[i].first, v)) g_back.erase(g_back.begin() + ptrdiff_t(i)); }
void keepBack(const Entity& v) { letSee(v), g_back.push_back({v, now() + 30}); }
bool keptBack(const Entity& v) { for (auto& b : g_back) if (same(b.first, v)) return now() < b.second; return false; }
bool made(const Entity& v) { for (auto& w : g_all) if (same(w->v, v) && !w->waits && (w->state == 1 || w->state == 2 || w->state == -1)) return true; return false; }
void start(const Entity& v, bool heli, float seed, float gapNose, float gapTail, bool pieces, float side = 0, float wingGround = 0, const Shape* was = nullptr, float under = -1e9f, float firstAt = 1e9f) {
    for (auto& w : g_all) if (same(w->v, v) && w->state >= 0 && w->state < 3) return;
    const uint64_t o = objectOf(v), draw = o ? ptr(o + 0x28) : 0;
    if (!draw || !is(ptr(draw + 8), kFine)) { logf("wreck: this one isn't drawn the way it's known"); return; }
    auto w = std::make_unique<Wreck>();
    w->v = v, w->draw = draw;
    const uint32_t n = at<uint32_t>(draw + 0x384);
    const uint64_t list = ptr(draw + 0x388);
    for (uint32_t i = 0; i < n && i < 256; ++i) {
        const uint64_t in = ptr(list + 0x18 * i + 0x10);
        if (is(in, kInfo) && std::find(w->infos.begin(), w->infos.end(), in) == w->infos.end()) w->infos.push_back(in);
    }
    const auto file = [&](uint64_t f) { if (is(f, kFile) && std::find(w->files.begin(), w->files.end(), f) == w->files.end()) w->files.push_back(f); };
    for (uint64_t in : w->infos) for (int k = 0x18; k < 0x2C0; k += 8) if (const uint64_t f = ptr(in + k); f != finest(in)) file(f);
    file(ptr(draw + 0x140));
    if (w->files.empty()) { logf("wreck: no models found (%u parts)", n); return; }
#ifdef LAB
    {
        int shared = 0, copies = 0, before = 0;
        for (auto& o : g_all) if (!same(o->v, v)) {
            for (uint64_t in : w->infos) shared += std::find(o->infos.begin(), o->infos.end(), in) != o->infos.end();
            for (auto& c : o->copies) for (uint64_t f : w->files) copies += f == c->newFile, before += f == c->file;
        }
        logf("SHARE: %zu infos, %zu files; with other wrecks: %d infos the same, %d files are their bent copies, %d their originals; draw %llX info %llX", w->infos.size(), w->files.size(), shared, copies, before, draw, w->infos.empty() ? 0 : w->infos[0]);
    }
#endif
    Shape& s = w->shape;
    alignas(16) float a[4] = {}, b[4] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v), reinterpret_cast<uint64_t>(a), reinterpret_cast<uint64_t>(b));
    const float L = b[1] - a[1], mid = (a[1] + b[1]) / 2;
    cockpitOf(v, &s.pane);
    s.seed = seed, s.heli = heli, s.whole = !pieces, s.ground = under, s.firstAt = firstAt;
    if (pieces && L > 7) {
        const auto way = [](float a0, float b0) { return (rnd(0, 1) < 0.5f ? -1.f : 1.f) * rnd(a0, b0); };
        if (!heli) s.cut[0] = mid + L * rnd(0.19f, 0.23f);
        s.cut[1] = mid - L * rnd(0.22f, 0.26f);
        const float k = std::min(1.f, L / 70);
        s.move[0] = {way(0.16f, 0.34f), way(0.12f, 0.4f), 0, rnd(2.5f, 5.f) * k, gapNose};
        s.move[1] = {way(0.14f, 0.32f), way(0.1f, 0.35f), 0, rnd(2.5f, 5.f) * k, gapTail};
    }
    if (pieces && side != 0 && L > 12 && !heli) {  // one wing's end lies some way off
        const float half = (b[0] - a[0]) / 2;
        s.wing = side, s.wingCut = half * rnd(0.42f, 0.56f), s.wingGround = wingGround, s.wingYaw = side * rnd(-0.7f, 0.25f);
        s.wingBy = {side * half * rnd(0.12f, 0.34f), -L * rnd(0.05f, 0.2f), 0};
    }
    s.droop[0] = rnd(0.05f, 0.3f), s.droop[1] = rnd(0.05f, 0.3f);
    if (was) s = *was, w->known = true;
    Wreck* p = w.get();
    g_all.push_back(std::move(w));
    p->by = std::thread(make, p);
}
// The cabin of an airliner is some seventy things of the game's own in its pool of objects (no script sees them): walls, rows of seats, galleys, stairs. They would
// stand there whole in the air where the hull fell away. Copies of theirs are drawn wrongly and slowly, so they burn: drawn from a model with nothing in it.
uint64_t nothing(uint64_t model) {  // the same model with no shapes in it; kept, there are only so many
    static auto& all = *new std::map<uint64_t, std::unique_ptr<uint8_t[]>>;  // as g_all: never taken apart
    static auto& old = *new std::map<uint64_t, std::vector<uint8_t>>;  // what it was made from. Once made it's never written to again: the game may be drawing from it
    std::vector<uint8_t> is2(0x110 + 4 * 0x10);
    if (!peek(model, is2.data(), 0x110)) return 0;
    for (int lod = 0; lod < 4; ++lod) if (const uint64_t l = ptr(model + 0x50 + 8 * lod)) peek(l, is2.data() + 0x110 + 0x10 * lod, 0x10);
    auto& b = all[model];
    if (b && old[model] == is2) return (reinterpret_cast<uint64_t>(b.get()) + 15) & ~15ull;
    (void)b.release();  // whoever is still drawn from it keeps it
    b = std::make_unique<uint8_t[]>(0x200), old[model] = is2;
    const uint64_t a = (reinterpret_cast<uint64_t>(b.get()) + 15) & ~15ull, list = a + 0x120;
    memcpy(reinterpret_cast<void*>(a), is2.data(), 0x110);
    for (int lod = 0; lod < 4; ++lod)
        if (const uint64_t l = ptr(model + 0x50 + 8 * lod)) {
            const uint64_t to = list + 0x10 * uint64_t(lod);
            memcpy(reinterpret_cast<void*>(to), is2.data() + 0x110 + 0x10 * lod, 0x10);
            *reinterpret_cast<uint16_t*>(to + 8) = 0;
            memcpy(reinterpret_cast<void*>(a + 0x50 + 8 * uint64_t(lod)), &to, 8);
        }
    return a;
}
struct InCabin { uint64_t body, draw, model; Place at; };
std::vector<InCabin> cabin(const Wreck& hull) {
    std::vector<InCabin> out;
    static uint64_t first = 0;
    static size_t many = 0;
    // The game's own table of them. Asking for a list would give every one a number, and the game stops when its 1850 numbers are used up: on VISE one list took 1100.
    const uint64_t table = ptr(base() + 0xABBE2E8);
    if (table && at<uint32_t>(table + 8) == kBodySize && ptr(table) && at<uint32_t>(table + 0xC) - 1u < 65536u) first = ptr(table), many = at<uint32_t>(table + 0xC);
    else if (!first || !is(first, kBody)) {  // not where it's known: from any object there is
        static std::vector<Entity> all(4096);
        if (GetModuleHandleA("vise_core.dll")) return out;  // see above
        const int most = 4096;
        const int n = std::min(most, worldGetAll(VH_WORLD_OBJECTS, all.data(), most));
        uint64_t one = 0;
        for (int i = 0; i < n && !one; ++i) { const uint64_t o = objectOf(all[size_t(i)]); if (is(o, kBody)) one = o; }
        if (!one) return out;
        const auto end = [&](int64_t step) {  // free places have no class: the end is where nothing is for long
            uint64_t good = one;
            int none = 0;
            for (uint64_t a = one + step; none < 6000; a += step) { uint64_t c = 0; if (!peek(a, &c, 8)) break; if (c == base() + kBody) good = a, none = 0; else ++none; }
            return good;
        };
        first = end(-int64_t(kBodySize)), many = (end(kBodySize) - first) / kBodySize + 1;
    }
    const Shape& s = hull.shape;
    for (size_t i = 0; i < many + (table ? 0 : 400); ++i) {
        const uint64_t o = first + i * kBodySize;
        uint64_t head[6];
        if (!peek(o, head, sizeof head)) break;
        const uint64_t draw = head[5];
        if (head[0] != base() + kBody || draw < 0x10000) continue;
        Place p;
        if (!placeOf(draw, hull.draw, &p)) continue;
        const float dz = p.at.z - s.zc;
        if (std::fabs(p.at.x) > 1.05f * s.r || p.at.y < s.lo.y || p.at.y > s.hi.y || dz < -1.2f * s.r || dz > 2.4f * s.r) continue;
        const uint64_t m = ptr(draw + 8);
        if (!is(m, kModel) && !is(m, kFine)) continue;
        out.push_back({o, draw, m, p});
    }
    return out;
}
// How far something reaches from the middle of the hull to a side, in the hull's radius: walls reach the skin, seats don't.
float reach(const Wreck& hull, const InCabin& t) {
    float most = 0;
    const uint64_t l = ptr(t.model + 0x50);
    for (int i = 0, n = l ? at<uint16_t>(l + 8) : 0; i < n && i < 64; ++i) {
        const uint64_t s = ptr(ptr(l) + 8 * uint64_t(i)), boxes = ptr(s + 0x18);
        float b[8];
        if (!boxes || !peek(boxes, b, sizeof b)) continue;
        for (int c = 0; c < 8; ++c) {
            const P q{b[c & 1 ? 4 : 0], b[c & 2 ? 5 : 1], b[c & 4 ? 6 : 2]};
            most = std::fmax(most, std::fabs(t.at.at.x + q.x * t.at.x.x + q.y * t.at.y.x + q.z * t.at.z.x));
        }
    }
    return most / hull.shape.r;
}
float g_walls = 0.93f;  // what reaches farther than this is hidden in a hull that stays whole: it would stand through the dents, and it can't be blackened
Shape all(const Shape& s) { Shape t = s; if (!s.next.empty()) t.open = s.next, t.next.clear(); return t; }  // with every opening it will have: nobody sees into the cabin before
void lookInside(Wreck& hull) {
    size_t gone = 0, fresh = 0;
    if (hull.burnState == 2) {
        hull.burning.join(), hull.burnState = 0;
        int n = 0, tris = 0;
        for (size_t i = 0; i < hull.burnt.size(); ++i) {
            Wreck& b = *hull.burnt[i];
            if (b.state != 1) continue;
            b.state = 2, b.laterAt = now() + 5;
            const uint64_t from = b.copies[0]->model, to = b.copies[0]->newModel;
            if (ptr(hull.bodies[i]) == base() + kBody && ptr(hull.bodies[i] + 0x28) == b.draw && ptr(b.draw + 8) == from && put(b.draw + 8, to)) hull.things.push_back({hull.bodies[i], b.draw, from, to}), ++n, tris += b.gone;
        }
        logf("wreck: the ceiling of %d things burnt away (%d triangles)", n, tris);
    }
    for (const InCabin& t : cabin(hull)) {
        // Two aircraft that lie in each other: what's in the cabin belongs to one of them. The other would put back a model that's gone by then.
        if (std::any_of(g_all.begin(), g_all.end(), [&](auto& w) { return w.get() != &hull && (std::find(w->bodies.begin(), w->bodies.end(), t.body) != w->bodies.end() || std::find(w->felt.begin(), w->felt.end(), t.body) != w->felt.end() || std::any_of(w->things.begin(), w->things.end(), [&t](const Thing& x) { return x.body == t.body || x.now == t.model; })); })) continue;
        if (hull.shape.whole && std::find(hull.felt.begin(), hull.felt.end(), t.body) == hull.felt.end()) {
            hull.felt.push_back(t.body);
            openThing(t.body, t.at, all(hull.shape), &hull.roof);
            if (hull.burnState != 1 && reach(hull, t) < g_walls) {
                auto w = std::make_unique<Wreck>();
                w->draw = t.draw, w->known = true, w->infos.push_back(t.model), w->shape = all(hull.shape), w->shape.ceiling = true;
                w->shape.in[0] = t.at.x, w->shape.in[1] = t.at.y, w->shape.in[2] = t.at.z, w->shape.in[3] = t.at.at;
                hull.burnt.push_back(std::move(w)), hull.bodies.push_back(t.body), ++fresh;
            } else if (hull.burnState == 1) hull.felt.pop_back();  // next time
        }
        if (std::any_of(hull.things.begin(), hull.things.end(), [&t](const Thing& x) { return x.now == t.model; })) continue;
        if (hull.shape.whole && reach(hull, t) < g_walls) continue;
        const uint64_t none = nothing(t.model);
        if (none && put(t.draw + 8, none)) hull.things.push_back({t.body, t.draw, t.model, none}), ++gone;
    }
    if (gone) logf("wreck: %zu things of the cabin gone", gone);
    if (fresh) {
        hull.burnState = 1;
        Wreck* h = &hull;
        hull.burning = std::thread([h] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (auto& b : h->burnt) if (b->state == 0) make(b.get()); h->burnState = 2; });
    }
}
void lookForMore(Wreck& w) {  // up close the game loads finer models: they get bent as well
    gather(w.draw, &w.infos);
    std::vector<uint64_t> found;
    for (uint64_t in : w.infos)
        for (int k = 0x18; k < 0x2C0; k += 8) {
            const uint64_t f = ptr(in + k);
            if (!is(f, kFile) || f == finest(in) || std::find(found.begin(), found.end(), f) != found.end()) continue;
            bool known = false;
            for (auto& o : g_all) if (o->state != 3 && same(o->v, w.v)) {
                known |= std::find(o->files.begin(), o->files.end(), f) != o->files.end();
                for (auto& c : o->copies) known |= c->newFile == f;
            }
            if (known) continue;
            // just loaded, it isn't finished: what's copied then has no views yet, and the card trips over it. It has to have been the same for a while.
            static auto& seen = *new std::map<uint64_t, std::pair<double, std::unique_ptr<Copy>>>;
            static auto& when = *new std::map<uint64_t, int>;
            auto& e = seen[f];
            auto c = std::make_unique<Copy>();
            const bool all = walk(f, c.get());
            int other = 0;
            if (e.second) for (auto& b : c->blocks) { const auto it = e.second->blocks.find(b.first); other += it == e.second->blocks.end() || it->second.second != b.second.second; }
            const bool equal = e.second && all && !other && c->blocks.size() == e.second->blocks.size();
            e.second = std::move(c);
            if (!equal) { e.first = now(), when[f] = g_frame; continue; }
            if (now() - e.first < 2.5 || g_frame - when[f] < 2 * g_calm) continue;
            seen.erase(f), when.erase(f);
            found.push_back(f);
        }
    if (found.empty()) return;
    auto n = std::make_unique<Wreck>();
    n->v = w.v, n->draw = w.draw, n->shape = w.shape, n->infos = w.infos, n->files = std::move(found), n->more = true;
    Wreck* p = n.get();
    g_all.push_back(std::move(n));
    p->by = std::thread(make, p);
}
int g_lists = 1;
void show(Wreck& w) {
    const auto mine = [](const Copy& c) { return g_keep & 256 ? c.file : c.newFile; };
    const auto swap = [&](uint64_t a) {
        const uint64_t v = ptr(a);
        for (auto& c : w.copies) {
            if (v != c->file && v != c->model) continue;
            const uint64_t to = g_keep & 256 ? v : v == c->file ? c->newFile : c->newModel;  // 256, tests: the game's own, only without the finest
            if (to == v) break;
            bool known = false;
            for (Slot& s : w.slots) if (s.at == a) s.was = v, s.now = to, known = true;
            if (!known) w.slots.push_back({a, v, to});
            put(a, to);
        }
    };
    // Only what's drawn (a block of 0x48 for each distance from +0x90 on: the file, +8 the one it fades to, +0x10 which level of it and which parts), not the list of
    // what's loaded (+0x18 to +0x28): the game takes that apart when it unloads something.
    for (uint64_t in : w.infos) {
        for (int k = 0x90; k < 0x2C0; k += 8) swap(in + k);
        if (g_lists) for (int k : {0x18, 0x20, 0x28}) swap(in + k);
        const uint64_t f = finest(in), was = ptr(in + 0x90);
        // The finest of all, once it has been loaded anew after an explosion, makes the card read past everything when it's a bent copy (5 of 5). The next one takes its
        // place in the list, so nobody sees the whole hull again up close, and it's half the points.
        if (f && !g_finest)
            for (auto& c : w.copies)
                if (ptr(in + 0x20) == mine(*c)) {
                    bool known = false;
                    for (Slot& s : w.slots) if (s.at == in + 0x18) s.was = f, s.now = mine(*c), known = true;
                    if (!known) w.slots.push_back({in + 0x18, f, mine(*c)});
                    put(in + 0x18, mine(*c));
                }
        if (!f || was != f) continue;
        for (auto& c : w.copies)
            if (ptr(in + 0xD8) == mine(*c)) {
                const auto one = [&w](uint64_t a, uint64_t from, uint64_t to) {
                    for (Slot& s : w.slots) if (s.at == a) { s.was = from, s.now = to; return; }
                    w.slots.push_back({a, from, to});
                };
                const uint64_t how = ptr(in + 0xE8);
                one(in + 0x90, f, mine(*c)), one(in + 0xA0, ptr(in + 0xA0), how);
                put(in + 0xA0, how), put(in + 0x90, mine(*c));
            }
    }
}
bool ours(const Wreck& w) { const uint64_t o = objectOf(w.v); return o && ptr(o + 0x28) == w.draw; }  // it's still there, and still drawn by the same
bool still(const Wreck& w, uint64_t was) {  // that model of the game's is still there, as it was when it was copied
    for (auto& c : w.copies) if (was == c->file || was == c->model) return (!c->file || (is(c->file, kFile) && ptr(c->file + 0x18) == c->model)) && (is(c->model, kFine) || is(c->model, kModel)) && !c->parts.empty() && std::all_of(c->parts.begin(), c->parts.end(), [](const Points& q) { return is(q.buffer, kPoints) && ptr(q.buffer + 0x18) == q.data && ptr(q.buffer + 0x38) == q.gpu; });
    return is(was, kFile) || is(was, kModel) || is(was, kFine);
}
#ifdef LAB
// Whether the models it was copied from are still what they were then: our copies use the game's own points and views wherever nothing was bent, and those go with them.
// 0 the same, 1 something in them is another, 2 one is gone.
int drift(const Wreck& w, const char* when) {
    int worst = 0;
    const double t0 = now();
    for (auto& c : w.copies) {
        if (c->first.empty()) continue;
        Copy d;
        const bool all = walk(c->file ? c->file : c->model, &d);
        int gone = 0, bytes = 0, none = 0; uint64_t one = 0, was = 0, is2 = 0; size_t at1 = 0, size1 = 0;
        for (auto& b : c->first) {
            const auto it = d.blocks.find(b.first);
            if (it == d.blocks.end()) { ++gone; continue; }
            const auto &x = b.second.second, &y = it->second.second;
            for (size_t i = 0; i + 8 <= std::min({x.size(), y.size(), kListEnd}); i += 8) if (memcmp(x.data() + i, y.data() + i, 8)) if (none += !memcmp(x.data() + i, "\0\0\0\0\0\0\0", 8), !bytes++) one = b.first, at1 = i, size1 = x.size(), memcpy(&was, x.data() + i, 8), memcpy(&is2, y.data() + i, 8);
        }
        if (all && !gone && !bytes) continue;
        worst = std::max(worst, all && !gone ? 1 : 2);
        logf("DRIFT %s: model %llX of %llX: read %d, %d of %zu blocks gone, %d words other (%d were nothing), first in %llX of %zu at %zX: %llX -> %llX", when, c->file ? c->file : c->model, w.draw, all, gone, c->first.size(), bytes, none, one, size1, at1, was, is2);
    }
    if (g_tell) logf("DRIFT %s: %d, %.1f ms", when, worst, (now() - t0) * 1000);
    return worst;
}
#endif
void release(Wreck& w) {
#ifdef LAB
    if (w.state == 2) { int gone = 0, back = 0, other = 0; for (const Slot& s : w.slots) (ptr(s.at) != s.now ? other : still(w, s.was) ? back : gone)++; logf("RELEASE: ours %d; of %zu slots %d go back, %d would go back to a model that's gone, %d the game changed", ours(w), w.slots.size(), back, gone, other); }
#endif  // the game's own models back, and what we made goes once the card is done with it
    // Some of the game's models are gone by now: it let go of them while ours stood in their place. Put back, such a one is drawn when somebody returns, and the card is reset.
    // Another of the same aircraft goes there, or nothing: then the game loads it anew.
    if (w.state == 2 && ours(w)) {
        uint64_t good = 0;
        for (const Slot& s : w.slots) if (is(s.was, kFile) && still(w, s.was)) good = s.was;
        for (const Slot& s : w.slots) if (ptr(s.at) == s.now) put(s.at, still(w, s.was) ? s.was : is(s.now, kFile) ? good : 0);
        // copies of ours the game moved elsewhere in the list
        for (uint64_t in : w.infos) for (int k = 0x18; k < 0x2C0; k += 8) for (auto& c : w.copies) if (c->newFile && ptr(in + k) == c->newFile) put(in + k, still(w, c->file) ? c->file : good);
    }
    closeRoof(&w.roof);
    w.state = 3, w.freeAt = now() + 5;
    if (!w.more) for (auto& o : g_all) if (o->more && o->state == 2 && same(o->v, w.v)) release(*o);
    for (const Thing& t : w.things) if (ptr(t.body) == base() + kBody && ptr(t.body + 0x28) == t.draw && ptr(t.draw + 8) == t.now) put(t.draw + 8, t.model);
}
// The same models once more with every opening in them, while the first ones are drawn.
void prepare(Wreck& w) {
    auto n = std::make_unique<Wreck>();
    n->v = w.v, n->draw = w.draw, n->infos = w.infos, n->files = w.files, n->shape = all(w.shape), n->known = true, n->more = w.more, n->waits = true;
    Wreck* p = n.get();
    g_all.push_back(std::move(n));
    p->by = std::thread(make, p);
}
// The other opening opens: 1 done, 0 not ready yet, -1 it can't.
int openNext(const Entity& v) {
    std::vector<std::pair<Wreck*, Wreck*>> all2;
    for (auto& w : g_all) {
        if (!same(w->v, v) || w->waits || w->shape.next.empty() || w->state == 3 || w->state == -1) continue;
        if (w->state != 2 || w->burnState != 0) return 0;
        Wreck* b = nullptr;
        for (auto& o : g_all) if (o->waits && o->state != 3 && same(o->v, v) && o->files == w->files) b = o.get();
        if (!b) return -1;
        if (b->state != 4) return 0;
        all2.push_back({w.get(), b});
    }
    if (all2.empty()) return -1;
    const double t = now();
    for (auto& e : all2) {
        Wreck &a = *e.first, &b = *e.second;
        const auto other = [&](uint64_t x) -> uint64_t {
            if (x) for (auto& c : a.copies) for (auto& d : b.copies) if (c->file == d->file && c->model == d->model) { if (x == c->newFile) return d->newFile; if (x == c->newModel) return d->newModel; }
            return 0;
        };
        for (const Slot& s : a.slots) {
            const uint64_t n = other(s.now);
            if (n && ptr(s.at) == s.now) put(s.at, n);
            b.slots.push_back({s.at, s.was, n ? n : s.now});
        }
        for (uint64_t in : a.infos) for (int k = 0x18; k < 0x2C0; k += 8) if (const uint64_t n = other(ptr(in + k))) put(in + k, n);
        a.slots.clear();
        b.burnt = std::move(a.burnt), b.bodies = std::move(a.bodies), b.felt = std::move(a.felt), b.things = std::move(a.things);
        a.burnt.clear(), a.bodies.clear(), a.felt.clear(), a.things.clear();
        std::vector<Swap> hull(a.roof.begin(), a.roof.begin() + ptrdiff_t(std::min(a.hullRoof, a.roof.size()))), rest(a.roof.begin() + ptrdiff_t(hull.size()), a.roof.end());
        a.roof.clear(), closeRoof(&hull);
        if (!b.more && b.shape.whole) openRoof(objectOf(b.v), b.shape, &b.roof);
        b.hullRoof = b.roof.size(), b.roof.insert(b.roof.end(), rest.begin(), rest.end());
        a.state = 3, a.freeAt = t + 5, b.waits = false, b.state = 2, b.laterAt = t + 5;
    }
    logf("wreck: the other opening, %zu models", all2.size());
    return 1;
}
bool holds(const Entity& v) { for (auto& w : g_all) if (same(w->v, v) && w->state >= 0 && w->state < 3) return true; return false; }
// Wrecks somebody went far away from have the game's own models back; who returns sees each as it was.
struct Left { Entity v; Shape shape; double at; };
// Where one was taken away: the game puts the one you flew last there again, whole, with another number.
struct Gone { uint64_t model; Vector3 at; double when; };
std::vector<Gone> g_gone;
void remember(const Wreck& w) {
    if (w.more || !w.kind) return;
    if (g_gone.size() > 7) g_gone.erase(g_gone.begin());
    g_gone.push_back({w.kind, w.spot, now()});
}
bool wasHere(uint64_t model, Vector3 at) { for (auto& g : g_gone) if (g.model == model && now() - g.when < 900 && len(g.at - at) < 5.f) return true; return false; }
std::function<void(const Entity&)> g_again;  // called when one is being made again
void comeBack(double t) {
    static auto& left = *new std::deque<Left>;
    for (auto& w : g_all) if (w->state == 2 && !w->more && ENTITY::DOES_ENTITY_EXIST(w->v) && len(pos(w->v) - pos(me())) > 1e9f) {
        left.push_back({w->v, w->shape, 0});
        if (left.size() > 8) left.pop_front();
    }
    for (size_t i = 0; i < left.size();) {
        Left& l = left[i];
        if (!ENTITY::DOES_ENTITY_EXIST(l.v)) { left.erase(left.begin() + ptrdiff_t(i)); continue; }
        if (holds(l.v) ? (l.at > 0 && t > l.at + 1) : false) { left.erase(left.begin() + ptrdiff_t(i)); continue; }
        if (t >= l.at && !holds(l.v) && len(pos(l.v) - pos(me())) < 500.f) {
            l.at = t + 2;
            start(l.v, l.shape.heli, l.shape.seed, 0, 0, !l.shape.whole, 0, 0, &l.shape);
            if (g_again) g_again(l.v);
        }
        ++i;
    }
}
#include "pit.h"
void tick() {
    ++g_frame;
    pits();
    static double next = 0;
    const double t = now();
    const bool slow = t >= next;
    if (slow) next = t + 0.25, comeBack(t);
    for (size_t i = 0; i < g_all.size();) {
        Wreck& w = *g_all[i];
        if (w.state == 1 && !w.waits && keptBack(w.v)) {  // made, not shown yet
        } else if (w.state == 1 || w.state == -1) {
            if (w.by.joinable()) w.by.join();
            if (w.waits) {
                const bool good = w.state == 1 && ours(w) && std::all_of(w.copies.begin(), w.copies.end(), [&](auto& c) { return still(w, c->file ? c->file : c->model); });
                w.state = good ? 4 : 3, w.freeAt = t + 5;
                logf("wreck: with both openings %s, made in %.0f ms", good ? "ready" : "NOT made", w.ms);
            } else if (w.state == 1 && ours(w)) {
#ifdef LAB
                drift(w, "shown");
#endif
                show(w), w.state = 2, w.laterAt = t + 5;
                if (!w.more && w.shape.whole) if (const int k = openRoof(objectOf(w.v), w.shape, &w.roof)) logf("roof: %d pieces changed", k);
                w.hullRoof = w.roof.size();
                if (!w.shape.next.empty()) prepare(w);
                logf("wreck: %d points bent, %d triangles gone, %u views, %zu models, %.0f MB, made in %.0f ms; hull %.1f m thick", w.points, w.gone, w.views.n, w.copies.size(), double(w.bytes) / 1048576, w.ms, w.shape.r * 2);
            } else { if (w.state == -1) logf("wreck: couldn't be made"); release(w); }
        } else if (w.state == 2 && !slow) {
            if (ours(w)) show(w);  // the game writes anew what's drawn, now and then
        } else if (w.state == 2) {
            if (!w.later.empty() && t > w.laterAt) { for (IUnknown* u : w.later) u->Release(); w.later.clear(); }
            if (w.burnState == 0) for (auto& b : w.burnt) if (!b->later.empty() && t > b->laterAt) { for (IUnknown* u : b->later) u->Release(); b->later.clear(); }
            const bool left = ENTITY::DOES_ENTITY_EXIST(w.v) && len(pos(w.v) - pos(me())) > 1200.f;  // also when the game let go of what it's drawn with first: it stood there whole again otherwise
            if (ENTITY::DOES_ENTITY_EXIST(w.v)) w.spot = pos(w.v), w.kind = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, w.v);
            if (!left && !ours(w)) { if (!ENTITY::DOES_ENTITY_EXIST(w.v)) remember(w); release(w); }
            else if (left) {
                // Far away the game lets go of the aircraft's models, and takes apart what ours share with them. Whoever came back to such a wreck had the graphics card
                // reset, whatever was put back. So the wreck goes, all of it.
                release(w);
                Entity v = w.v;
                remember(w);
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
                ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
                logf("wreck: far away, taken away%s", ENTITY::DOES_ENTITY_EXIST(w.v) ? " (still there)" : "");
            } else {
                show(w);  // the game may have put another one in since
#ifdef LAB
                drift(w, "later");
#endif
                if (t >= w.nextLook) {
                    w.nextLook = t + 1;
                    if (!w.more) { lookInside(w); lookForMore(w); }
                }
            }
        } else if (w.state == 4 && !holds(w.v)) {
            w.state = 3, w.freeAt = t + 5;
        } else if (w.state == 3 && t > w.freeAt) {
            if (w.by.joinable()) w.by.join();  // a thread not joined ends the whole game when its wreck goes
            if (w.burning.joinable()) w.burning.join();
            for (auto& b : w.burnt) {
                for (IUnknown* u : b->later) u->Release();
                giveBack(&b->views);
                if (b->card.what) (*reinterpret_cast<unsigned long(__stdcall***)(void*)>(b->card.what))[2](b->card.what);
            }
            for (IUnknown* u : w.later) u->Release();
            giveBack(&w.views);
            if (w.card.what) (*reinterpret_cast<unsigned long(__stdcall***)(void*)>(w.card.what))[2](w.card.what);
            g_all.erase(g_all.begin() + ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}
// Where a place on the whole aircraft is now, on the wreck; the way it was turned as well. False when it isn't broken (yet).
bool moved(const Entity& v, Vector3* at, float* yaw = nullptr) {
    for (auto& w : g_all) {
        if (w->state != 2 || !same(w->v, v)) continue;
        const P p{at->x, at->y, at->z};
        const int k = w->shape.piece(p);
        const P q = w->shape.bend(p, k);
        *at = V(q.x, q.y, q.z);
        if (yaw) *yaw = k == 1 || k == 2 ? w->shape.move[k - 1].yaw : k == 3 ? w->shape.wingYaw : 0;
        return true;
    }
    return false;
}
const Shape* shapeOf(const Entity& v) { for (auto& w : g_all) if (w->state == 2 && same(w->v, v)) return &w->shape; return nullptr; }
const Shape* planOf(const Entity& v) { for (auto& w : g_all) if (w->state >= 0 && w->state < 3 && w->planned && !w->shape.open.empty() && same(w->v, v)) return &w->shape; return nullptr; }
// One made ahead and not shown yet: whether the game has other models of it by now.
bool stale(const Entity& v) {
    for (auto& w : g_all) {
        if (!same(w->v, v) || w->more || w->waits || w->state != 1) continue;
        if (!ours(*w)) return true;
        std::vector<uint64_t> infos;
        gather(w->draw, &infos);
        for (uint64_t in : infos) for (int k = 0x18; k < 0x2C0; k += 8)
            if (const uint64_t f = ptr(in + k); is(f, kFile) && f != finest(in) && std::find(w->files.begin(), w->files.end(), f) == w->files.end()) return true;
    }
    return false;
}
// It was made for a crash that didn't come: never shown.
void forget(const Entity& v) { for (auto& w : g_all) if (same(w->v, v) && !w->more && w->state >= 0 && w->state < 2) { if (w->state == 1) { if (w->by.joinable()) w->by.join(); release(*w); } else { keepBack(v); return; } } letSee(v); }
#ifdef LAB
void tellFiles() {  // tests: which models each wreck's aircraft has where, and which of them are ours
    for (auto& w : g_all) {
        logf("FILES: wreck of %llX state %d more %d, %zu infos, %zu files, %zu copies, ours %d, back %d", w->draw, w->state.load(), int(w->more), w->infos.size(), w->files.size(), w->copies.size(), int(w->state != 3 && ours(*w)), int(keptBack(w->v)));
        if (w->more || w->state == 3) continue;
        for (uint64_t in : w->infos) {
            std::string l;
            for (int k = 0x18; k < 0x2C0; k += 8) {
                const uint64_t f = ptr(in + k);
                if (!is(f, kFile)) continue;
                char b[80]; const char* what = f == finest(in) ? "finest" : "?";
                for (auto& o : g_all) for (auto& c : o->copies) { if (c->newFile == f) what = "OURS"; if (c->file == f) what = "copied"; }
                for (auto& o : g_all) if (*what == '?' && std::find(o->files.begin(), o->files.end(), f) != o->files.end()) what = "listed";
                snprintf(b, sizeof b, " %X:%llX=%s", k, f & 0xFFFFFFF, what), l += b;
            }
            logf("FILES:  info %llX:%s", in, l.c_str());
        }
    }
}
#endif
void releaseAll() { for (auto& w : g_all) if (w->state == 2) release(*w); }
}  // namespace wreck
