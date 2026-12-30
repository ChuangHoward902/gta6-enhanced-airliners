// The wreck's triangles made anew: finer where the hull burnt or was dented, so that soot has a soft edge and a dent has a shape. Included by wreck.h, in its namespace.
//
// Formats (build 1.0.2.1), beside what wreck.h says:
//   points: the head has a word for each field, where it begins << 7 | what it is made of; what the buffer holds says the same for our side: 52 beginnings, +0xD0 how wide,
//   +0x104 which format, +0x138 points << 10 | bytes a point << 2 | 1. Field 0 the place, 4 the normal (an octahedron, 10 + 10 bits; the rest: the tangent's turn),
//   9 the tangent, 20 what it moves with, 24 colour (4th byte: the paint's number, each triangle has that of its first corner), 25 its shade and (4th byte) which picture,
//   by the first corner too, 28 to 31 places in pictures,
//   33 where in the boxes it is that the game dents it by (see cage).
//   16 and 20: up to four bones it moves with (20) and how much with each (16, bytes).
//   triangles: a group is 4 words: points - 1 | triangles - 1 << 7 | radius (half) << 16; first point's number | first triangle << 16; middle x | y << 12, z, each in
//   sixteenths of a metre from -128 on, and over z the way it faces (0: seen from anywhere).
//   a triangle: 3 x 7 bits, then its group's number.
//   a part says it too: +8 of its list groups | triangles << 16, +0xC numbers << 8: that's how much of it is drawn
#pragma once

float fromHalf(uint16_t h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(float(m), -24) : std::ldexp(float(m | 1024), e - 25);
    return h & 0x8000 ? -v : v;
}
uint16_t toHalf(float v) {
    const uint16_t s = v < 0 ? 0x8000 : 0;
    v = std::fabs(v);
    if (!(v < 65000.f)) return uint16_t(s | 0x7BFF);
    if (v < 6.1e-5f) return uint16_t(s | uint16_t(v * 16777216.f + 0.5f));
    int e;
    const float m = std::frexp(v, &e);
    return uint16_t(s + (uint32_t(e + 14) << 10) + uint32_t((m * 2 - 1) * 1024 + 0.5f));
}
P normalOf(uint32_t w) {
    float x = float(w & 1023) / 511.5f - 1, y = float(w >> 10 & 1023) / 511.5f - 1;
    const float z = 1 - std::fabs(x) - std::fabs(y);
    if (z < 0) { const float a = (1 - std::fabs(y)) * (x < 0 ? -1.f : 1.f), b = (1 - std::fabs(x)) * (y < 0 ? -1.f : 1.f); x = a, y = b; }
    const float l = std::sqrt(x * x + y * y + z * z);
    return {x / l, y / l, z / l};
}
uint32_t normalTo(P n) {
    const float l = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
    if (!(l > 1e-9f)) return 512 | 512 << 10;
    float x = n.x / l, y = n.y / l;
    if (n.z < 0) { const float a = (1 - std::fabs(y)) * (x < 0 ? -1.f : 1.f), b = (1 - std::fabs(x)) * (y < 0 ? -1.f : 1.f); x = a, y = b; }
    const auto q = [](float v) { return uint32_t(std::clamp((v + 1) * 511.5f + 0.5f, 0.f, 1023.f)); };
    return q(x) | q(y) << 10;
}

template <class F> void many(size_t n, F one) {  // for each of them, on a few threads that step back for the game
    if (n < 4000) { for (size_t i = 0; i < n; ++i) one(i); return; }
    std::atomic<size_t> next{0};
    const auto work = [&] { for (size_t a; (a = next.fetch_add(1024)) < n;) for (size_t i = a, e = std::min(n, a + 1024); i < e; ++i) one(i); };
    std::thread t[4];
    for (auto& x : t) x = std::thread([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); work(); });
    work();
    for (auto& x : t) x.join();
}
bool g_oldCage = false;  // tests: as it was before
bool g_oneBone = false;  // tests: new points move with a third corner's bones, as it was before
struct Tri { uint32_t c[3]; };  // the first corner is the one it's painted like
// The way a point faces: packed the game's way (format 41), or, on the ground seen from farther off, in three times ten bits (format 24).
P facing(uint32_t f, int format) {
    if (format != 24) return normalOf(f);
    const auto one = [&](int by) { return float(f >> by & 1023) / 511.5f - 1.f; };
    return {one(0), one(10), one(20)};
}
uint32_t faced(uint32_t f, int format, P n) {
    if (format != 24) return (f & 0xFFF00000u) | normalTo(n);
    const float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (l < 1e-9f) return f;
    const auto one = [&](float v) { return uint32_t(std::clamp(int((v / l + 1.f) * 511.5f + 0.5f), 0, 1023)); };
    return (f & 0xC0000000u) | one(n.x) | one(n.y) << 10 | one(n.z) << 20;
}
// What's known of the boxes an aircraft dents by (Mesh::cage), from the points of all its parts: one part has sometimes only a few in a box, all in a line.
struct CageSum { double n = 0, p[3] = {}, q[3] = {}, pp[3][3] = {}, pq[3][3] = {}; };
using CageSums = std::unordered_map<uint32_t, CageSum>;
void addTo(CageSums* all, const std::vector<P>& at, const uint8_t* field33) {
    for (size_t v = 0; v < at.size(); ++v) {
        uint16_t h[4];
        memcpy(h, field33 + v * 8, 8);
        CageSum& s = (*all)[h[0]];
        const double p[3] = {at[v].x, at[v].y, at[v].z};
        s.n += 1;
        for (int i = 0; i < 3; ++i) { s.p[i] += p[i], s.q[i] += h[i + 1]; for (int j = 0; j < 3; ++j) s.pp[i][j] += p[i] * p[j], s.pq[i][j] += p[i] * h[j + 1]; }
    }
}
// Parts of one shape that are painted the same way, taken together: what gets too many points for one of them goes on in the next.
struct Mesh {
    int wide[52] = {}, format[52] = {};
    std::vector<P> at;                       // where, on the whole aircraft
    std::vector<uint8_t> field[52];
    std::vector<Tri> tris;
    size_t n() const { return at.size(); }
    uint32_t again(uint32_t v) {             // the same point once more
        const P p = at[v];
        at.push_back(p);
        for (int k = 1; k < 52; ++k) if (wide[k]) { const size_t w = size_t(wide[k]), o = field[k].size(); field[k].resize(o + w); memcpy(field[k].data() + o, field[k].data() + v * w, w); }
        return uint32_t(at.size() - 1);
    }
    // Field 33: the hull lies in some hundred boxes, and dents as those are bent: which box (16 bits), and where in it (three times 16 bits, 0 to 65535 from one side to the other).
    // So for each box: how far one goes in it with each metre. From the points it has.
    struct Side { float by[3][3]; };
    std::unordered_map<uint32_t, Side> cage;
    uint32_t box(uint32_t v) const { uint16_t h; memcpy(&h, field[33].data() + size_t(v) * 8, 2); return h; }
    void learnCage(const CageSums& all) {
        cage.clear();
        if (wide[33] != 8 || format[33] != 16) return;
        for (uint32_t v = 0; v < n(); ++v) if (!all.count(box(v))) return;
        for (auto& e : all) {
            const CageSum& s = e.second;
            double a[3][3], c[3][3];
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) a[i][j] = s.pp[i][j] / s.n - s.p[i] * s.p[j] / s.n / s.n + (i == j ? 1e-5 : 0), c[i][j] = s.pq[i][j] / s.n - s.p[i] * s.q[j] / s.n / s.n;
            const auto minor = [&](int i, int j) { const int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3; return a[i1][j1] * a[i2][j2] - a[i1][j2] * a[i2][j1]; };
            const double det = a[0][0] * minor(0, 0) + a[0][1] * minor(0, 1) + a[0][2] * minor(0, 2);
            Side w{};
            if (std::fabs(det) > 1e-18) for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { double x = 0; for (int k = 0; k < 3; ++k) x += minor(k, i) / det * c[k][j]; w.by[i][j] = float(x); }
            cage[e.first] = w;
        }
    }
    float goTo(uint32_t from, const P& p, float* to) const {  // where p is in the box of that point; how far outside it
        uint16_t h[4];
        memcpy(h, field[33].data() + size_t(from) * 8, 8);
        const Side& w = cage.at(h[0]);
        const float d[3] = {p.x - at[from].x, p.y - at[from].y, p.z - at[from].z};
        float out = 0;
        for (int j = 0; j < 3; ++j) to[j] = float(h[j + 1]) + d[0] * w.by[0][j] + d[1] * w.by[1][j] + d[2] * w.by[2][j], out = std::fmax(out, std::fmax(-to[j], to[j] - 65535.f));
        return out;
    }
    void setCage(uint32_t v, uint32_t which, const float* q) {
        uint16_t h[4] = {uint16_t(which)};
        for (int j = 0; j < 3; ++j) h[j + 1] = uint16_t(std::clamp(q[j] + 0.5f, 0.f, 65535.f));
        memcpy(field[33].data() + size_t(v) * 8, h, 8);
    }
    void inCage(uint32_t a, uint32_t b, uint32_t v) {  // v lies in the middle between them
        float p[3], q[3];
        const float x = goTo(a, at[v], p), y = goTo(b, at[v], q);
        if (box(a) == box(b)) { for (int j = 0; j < 3; ++j) p[j] = (p[j] + q[j]) / 2; setCage(v, box(a), p); }
        else if (x < y || (x == y && box(a) < box(b))) setCage(v, box(a), p); else setCage(v, box(b), q);
    }
    void moveTo(uint32_t v, const P& p) {  // to another place on the skin
        float q[3];
        if (!cage.empty() && !g_oldCage) goTo(v, p, q), setCage(v, box(v), q);
        at[v] = p;
    }
    // Three points in a thousand have their normal (and tangent) written another way, without the topmost bit. How isn't known: read like the others it points anywhere, and what was
    // between it and the next looked like a hole. So they're taken as they are.
    bool odd(uint32_t v) const { uint32_t f = 0; if (wide[4] == 4 && format[4] == 41) memcpy(&f, field[4].data() + size_t(v) * 4, 4); else return false; return !(f >> 31); }
    bool boned() const { return wide[16] == 4 && ((wide[20] == 4 && format[20] == 30) || (wide[20] == 8 && format[20] == 12)); }
    // A point between two moves with the bones of both, half as much with each: the four that count most. With those of one corner only it stays behind when they move.
    void mixBones(uint32_t a, uint32_t b, uint32_t v) {
        struct { int bone, much; } all[8];
        int n = 0, sum = 0;
        const auto bone = [&](uint32_t p, int i) -> int { const uint8_t* f = field[20].data() + size_t(p) * size_t(wide[20]); if (wide[20] == 4) return f[i]; uint16_t h; memcpy(&h, f + 2 * i, 2); return h; };
        for (uint32_t p : {a, b}) for (int i = 0; i < 4; ++i) {
            const int much = field[16][size_t(p) * 4 + size_t(i)], which = bone(p, i);
            if (!much) continue;
            sum += much;
            int j = 0;
            while (j < n && all[j].bone != which) ++j;
            if (j == n) all[n++] = {which, much}; else all[j].much += much;
        }
        if (!n) return;
        std::sort(all, all + n, [](const auto& x, const auto& y) { return x.much != y.much ? x.much > y.much : x.bone < y.bone; });
        n = std::min(n, 4);
        int kept = 0;
        for (int i = 0; i < n; ++i) kept += all[i].much;
        const int full = (sum + 1) / 2;
        int left = full;
        for (int i = 3; i >= 0; --i) {
            const int much = i >= n ? 0 : i ? all[i].much * full / kept : left, which = i < n ? all[i].bone : all[0].bone;
            left -= much;
            field[16][size_t(v) * 4 + size_t(i)] = uint8_t(std::min(much, 255));
            uint8_t* f = field[20].data() + size_t(v) * size_t(wide[20]);
            if (wide[20] == 4) f[i] = uint8_t(which); else { const uint16_t h = uint16_t(which); memcpy(f + 2 * i, &h, 2); }
        }
    }
    uint32_t middle(uint32_t a, uint32_t b, uint32_t like) {  // between two; what can't be mixed is that of a third
        const uint32_t v = again(like);
        if (boned() && !g_oneBone) mixBones(a, b, v);
        at[v] = {(at[a].x + at[b].x) / 2, (at[a].y + at[b].y) / 2, (at[a].z + at[b].z) / 2};
        for (int k : {4, 9, 24, 25, 26, 28, 29, 30, 31, 32, 33}) {
            const size_t w = size_t(wide[k]);
            if (!w) continue;
            uint8_t* f = field[k].data();
            if (k == 33 && !cage.empty() && !g_oldCage) { inCage(a, b, v); continue; }
            const uint8_t *x = f + a * w, *y = f + b * w;
            uint8_t* z = f + v * w;
            if (k == 4) {
                uint32_t p, q;
                memcpy(&p, x, 4), memcpy(&q, y, 4);
                if (odd(a) || odd(b)) { memcpy(z, odd(a) && !odd(b) ? y : x, 4); continue; }
                const P m = facing(p, format[k]), o = facing(q, format[k]);
                const uint32_t r = faced(p, format[k], {m.x + o.x, m.y + o.y, m.z + o.z});
                memcpy(z, &r, 4);
            } else if (k == 9) memcpy(z, odd(a) && !odd(b) ? y : x, w);
            else if (k < 28) {
                for (size_t i = 0; i < w; ++i) if ((k != 24 && k != 25) || i != 3) z[i] = uint8_t((x[i] + y[i] + 1) / 2);  // the fourth bytes are numbers: see paint
            }
            else if (format[k] == 38) for (int i = 0; i < 2; ++i) { uint16_t p, q; memcpy(&p, x + 2 * i, 2), memcpy(&q, y + 2 * i, 2); const uint16_t r = uint16_t(int16_t((int(int16_t(p)) + int(int16_t(q))) / 2));  // not halves: whole numbers, 8192 is 1
                memcpy(z + 2 * i, &r, 2); }
            else if (format[k] == 16) for (int i = 0; i < 2; ++i) { float p, q; memcpy(&p, x + 4 * i, 4), memcpy(&q, y + 4 * i, 4); p = (p + q) / 2; memcpy(z + 4 * i, &p, 4); }
            else memcpy(z, x, w);
        }
        return v;
    }
    bool flat(uint32_t a, uint32_t b) const {  // whether one can stand for the other in what a triangle has as a whole
        for (int k : {16, 20}) if (wide[k] && memcmp(field[k].data() + a * size_t(wide[k]), field[k].data() + b * size_t(wide[k]), size_t(wide[k]))) return false;
        return true;
    }
    uint8_t paint(uint32_t v) const { return wide[24] ? field[24][v * 4 + 3] : 0; }
    // The number in field 25 goes with the triangle's first corner as well: which picture. Mixed, or that of a neighbour, some other picture was there in the middle of the skin.
    uint32_t looks(uint32_t v) const { return paint(v) | (wide[25] == 4 ? uint32_t(field[25][size_t(v) * 4 + 3]) << 8 : 0u); }
};
bool triangles(const std::vector<uint32_t>& t, uint32_t points, std::vector<Tri>* to, uint32_t from) {
    if (t.size() < 8) return false;
    const uint32_t groups = t[0] & 0xFFFF, tris = t[1], used = t[2];
    const size_t first = 3 + size_t(groups) * 4, ids = first + tris;
    if (!groups || ids + (used + 1) / 2 > t.size()) return false;
    const uint16_t* id = reinterpret_cast<const uint16_t*>(t.data() + ids);
    size_t v = 0, n = first;
    for (uint32_t g = 0; g < groups; ++g) {
        const uint32_t w = t[3 + size_t(g) * 4], nv = (w & 127) + 1, nt = (w >> 7 & 127) + 1;
        if (v + nv > used || n + nt > ids) return false;
        for (uint32_t i = 0; i < nt; ++i) {
            const uint32_t x = t[n + i], c[3] = {x & 127, x >> 7 & 127, x >> 14 & 127};
            if (c[0] >= nv || c[1] >= nv || c[2] >= nv) continue;
            const uint32_t a = id[v + c[0]], b = id[v + c[1]], d = id[v + c[2]];
            if (a >= points || b >= points || d >= points || a == b || b == d || a == d) continue;
            to->push_back({{a + from, b + from, d + from}});
        }
        v += nv, n += nt;
    }
    return true;
}
// Sides longer than they may be there are halved, whichever triangle they belong to: so no gap opens between two.
template <class F> void refine(Mesh* m, F longest, size_t most) {
    std::vector<float> want;
    std::vector<uint8_t> halve;
    for (int round = 0; round < 7 && m->n() < most; ++round) {
        std::unordered_map<uint64_t, uint32_t> mid;
        std::vector<Tri> out;
        out.reserve(m->tris.size() * 5 / 4);
        const size_t had = want.size();
        want.resize(m->n());
        many(want.size() - had, [&](size_t i) { want[had + i] = longest(m->at[had + i]); });
        bool any = false;
        // whether each side is to be halved, the same answer from both its triangles
        const auto cut = [&](uint32_t a, uint32_t b) {
            const P &p = m->at[a], &q = m->at[b];
            const float l2 = (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z);
            float w = std::fmin(want[a], want[b]);
            if (l2 > 0.25f) w = std::fmin(w, longest({(p.x + q.x) / 2, (p.y + q.y) / 2, (p.z + q.z) / 2}));  // a long one may go through it
            return l2 > w * w;
        };
        halve.assign(m->tris.size(), 0);
        many(halve.size(), [&](size_t i) { const uint32_t* c = m->tris[i].c; halve[i] = uint8_t(cut(c[0], c[1]) | cut(c[1], c[2]) << 1 | cut(c[2], c[0]) << 2); });
        for (size_t i0 = 0; i0 < m->tris.size(); ++i0) {
            const Tri t = m->tris[i0];
            const uint32_t *c = t.c, f = c[0];
            const bool s[3] = {(halve[i0] & 1) != 0, (halve[i0] & 2) != 0, (halve[i0] & 4) != 0};
            const int k = s[0] + s[1] + s[2];
            if (!k || m->n() >= most) { out.push_back(t); continue; }
            any = true;
            uint32_t h[3] = {};
            for (int i = 0; i < 3; ++i) if (s[i]) {
                uint32_t a = c[i], b = c[(i + 1) % 3];
                if (a > b) std::swap(a, b);
                const uint64_t key = (uint64_t(a) << 32 | b) * 0x9E3779B97F4A7C15ull ^ m->looks(f);
                const auto it = mid.find(key);
                if (it != mid.end() && ((m->boned() && !g_oneBone) || m->flat(it->second, f)) && m->looks(it->second) == m->looks(f)) h[i] = it->second;
                else mid[key] = h[i] = m->middle(a, b, f);
            }
            const auto put = [&](uint32_t a, uint32_t b, uint32_t d) {  // painted like the first corner of what it was cut from: that one, or a new point, is its first
                const auto ok = [&](uint32_t v) { return v == f || v == h[0] || v == h[1] || v == h[2]; };
                if (ok(a)) out.push_back({{a, b, d}}); else if (ok(b)) out.push_back({{b, d, a}}); else out.push_back({{d, a, b}});
            };
            if (k == 3) put(c[0], h[0], h[2]), put(h[0], c[1], h[1]), put(h[2], h[1], c[2]), put(h[0], h[1], h[2]);
            else if (k == 1) { const int i = s[0] ? 0 : s[1] ? 1 : 2; const uint32_t a = c[i], b = c[(i + 1) % 3], d = c[(i + 2) % 3]; put(a, h[i], d), put(h[i], b, d); }
            else { const int i = !s[0] ? 0 : !s[1] ? 1 : 2; const uint32_t a = c[i], b = c[(i + 1) % 3], d = c[(i + 2) % 3], x = h[(i + 1) % 3], y = h[(i + 2) % 3]; put(a, b, x), put(a, x, y), put(y, x, d); }
        }
        m->tris.swap(out);
        if (!any) break;
    }
}
// Gives a triangle another paint: one of its corners has to have it, a new one if they're all taken.
void paintAs(Mesh* m, Tri* t, uint8_t what, std::vector<int16_t>* taken) {
    taken->resize(m->n(), -1);
    const uint32_t f = t->c[0];
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < 3; ++i) {
            const uint32_t v = t->c[i];
            if (!m->flat(v, f) || !(pass ? (*taken)[v] < 0 : (*taken)[v] == what)) continue;
            (*taken)[v] = what, m->field[24][v * 4 + 3] = what;
            *t = {{v, t->c[(i + 1) % 3], t->c[(i + 2) % 3]}};
            return;
        }
    const uint32_t v = m->again(f);
    taken->push_back(what), m->field[24][v * 4 + 3] = what, t->c[0] = v;
}
int g_groups = 2040, g_look = 0;
struct Chunk { std::vector<uint32_t> old, tri; uint32_t groups = 0, tris = 0, ids = 0; };  // the points it has (their numbers in the whole), and its triangles as the card wants them
std::vector<Chunk> chunks(const Mesh& m, const std::vector<P>& at) {
    std::vector<Chunk> all;
    std::vector<uint32_t> num(m.n(), UINT32_MAX), local(m.n(), UINT32_MAX), group, tris, heads, list;
    std::vector<uint16_t> ids;
    Chunk c;
    const auto endGroup = [&] {
        if (tris.empty()) return;
        P lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (uint32_t v : group) { const P& p = at[v]; lo = {std::fmin(lo.x, p.x), std::fmin(lo.y, p.y), std::fmin(lo.z, p.z)}, hi = {std::fmax(hi.x, p.x), std::fmax(hi.y, p.y), std::fmax(hi.z, p.z)}; }
        const auto cell = [](float a, float b) { return uint32_t(std::clamp((a + b) * 8 + 2048.5f, 0.f, 4095.f)); };
        const uint32_t x = cell(lo.x, hi.x), y = cell(lo.y, hi.y), z = cell(lo.z, hi.z);
        const P q{(float(x) - 2048) / 16, (float(y) - 2048) / 16, (float(z) - 2048) / 16};
        float r = 0;
        for (uint32_t v : group) { const P& p = at[v]; r = std::fmax(r, (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z)); }
        heads.insert(heads.end(), {uint32_t(group.size() - 1) | uint32_t(tris.size() - 1) << 7 | uint32_t(toHalf(std::sqrt(r) * 1.01f + 0.01f)) << 16, uint32_t(ids.size()) | uint32_t(list.size()) << 16, x | y << 12, z});
        for (uint32_t v : group) {
            if (num[v] == UINT32_MAX) num[v] = uint32_t(c.old.size()), c.old.push_back(v);
            ids.push_back(uint16_t(num[v])), local[v] = UINT32_MAX;
        }
        list.insert(list.end(), tris.begin(), tris.end());
        group.clear(), tris.clear();
    };
    const auto endChunk = [&] {
        endGroup();
        c.groups = uint32_t(heads.size() / 4), c.tris = uint32_t(list.size()), c.ids = uint32_t(ids.size());
        c.tri = {0xC0000000u | c.groups, c.tris, c.ids};
        c.tri.insert(c.tri.end(), heads.begin(), heads.end()), c.tri.insert(c.tri.end(), list.begin(), list.end());
        if (ids.size() & 1) ids.push_back(0);
        const size_t o = c.tri.size();
        c.tri.resize(o + ids.size() / 2), memcpy(c.tri.data() + o, ids.data(), ids.size() * 2);
        for (uint32_t v : c.old) num[v] = UINT32_MAX;
        if (all.size() < 8) logf("   piece %zu: %u groups, %u triangles, %u points, %u numbers", all.size(), c.groups, c.tris, unsigned(c.old.size()), c.ids);
        all.push_back(std::move(c)), c = {}, heads.clear(), list.clear(), ids.clear();
    };
    for (const Tri& t : m.tris) {
        int more = 0;
        for (uint32_t v : t.c) more += local[v] == UINT32_MAX;
        if (group.size() + size_t(more) > 126 || tris.size() >= 126) {
            endGroup();
            if (heads.size() / 4 >= size_t(g_groups) || c.old.size() > 65300 || ids.size() > 65200 || list.size() > 65200) endChunk();
        }
        uint32_t k[3];
        for (int i = 0; i < 3; ++i) { uint32_t& l = local[t.c[i]]; if (l == UINT32_MAX) l = uint32_t(group.size()), group.push_back(t.c[i]); k[i] = l; }
        tris.push_back(k[0] | k[1] << 7 | k[2] << 14 | uint32_t(heads.size() / 4) << 21);
    }
    if (!tris.empty() || !heads.empty()) endChunk();
    return all;
}
