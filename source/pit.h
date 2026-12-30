// A crater in the ground: what's seen of it and what one stands on, both. Included by wreck.h, in its namespace.
//
// The map is squares of 64 m, each drawn from a model of the same kind as an aircraft's (a thing of the map: class kMapThing, 0xE0 bytes, +0x28 its drawing object, which has
// the model at +8 and its place at +0x40). All of them lie in one list: base +0xA9EC938 -> +0 where, +8 how large each is, +0xC how many places.
// What one stands on is another thing: pieces of polygons (see roof.h; +0x130 the tree they're searched with: +0x40 a step, +0x20 the middle, +0x30 one over the step, +0x50 the
// boxes, 16 bytes each: from, to, both 3 x 16 bits, two numbers; +0x58 how many). The game goes to the piece itself, not by the list it's in, so here the piece is changed where
// it is. It has noted how low that piece goes, once: whoever is lower than that as a whole falls through. 0.8 m deep is good (measured), 2 m isn't.
#pragma once
constexpr uint64_t kMapThing = 0x62E3FE0, kMapList = 0xA9EC938, kPieces = 0x667B360, kPiece5 = 0x667B160;
int g_pitOnly = 3;  // tests: 1 what's felt, 2 what's seen
struct Box { float lo[3], hi[3]; };
struct Ground {                              // the pressed down piece: what's in it, before and now
    uint64_t piece = 0, points = 0, tree = 0, nodes = 0;
    std::vector<int16_t> wasPt, pt, wasNd, nd;
    float step = 0, mid = 0, wasStep = 0, wasMid = 0, wasTree[5] = {}, tree5[5] = {};  // of the tree: +0x08, +0x18, +0x28, +0x38, +0x48
    Box box{};
};
struct Square { std::unique_ptr<Wreck> w; Box box{}; };
struct Pit {
    bool eyes = false;  // only seen so far, from too far away for the game to have ground there that could be stood on                                 // hollows so near each other that they share parts of the ground
    int id = 0;
    std::vector<Hollow> holes;
    std::vector<Hollow> dirty;                 // where the ground changes with it; elsewhere it takes over what's there already, from the ones before it (`from`)
    std::vector<int> from;
    bool dead = false;                         // another one has taken its place, or will: never made again
    std::vector<Square> seen;                  // each square that has a part of it
    std::vector<std::shared_ptr<Ground>> felt;
    std::shared_ptr<const Sheet> sheet;        // its shape, which what's seen follows
    // The game changes the squares for finer or coarser ones as one moves about: those that come get the crater too, those that go are let go of.
    std::vector<Square> fresh;
    std::vector<std::pair<double, Square>> old;  // not drawn any more; when it can be freed
    std::atomic<int> looking{0};               // 1 the thread looks for new squares, 2 it's done
    double nextLook = 0;
    std::thread by;
    std::atomic<int> state{0};                 // 0 looked for, 1 found, 2 there, 3 not any more
    double next = 0, freeAt = 0, asked = 0;
    int tries = 0;
    int points = 0, full = 0;                  // of what's seen: now, and when it was made the first time
};
auto& g_pits = *new std::deque<std::unique_ptr<Pit>>;
bool any(const std::vector<Hollow>& all, const Box& b) { for (const Hollow& h : all) if (h.in(b.lo, b.hi)) return true; return false; }
// What's there may be ours already: a new one is always made from the game's own.
std::mutex g_ownLock;
auto& g_ownModels = *new std::map<uint64_t, uint64_t>;                  // our model of a square: the game's
auto& g_ownGround = *new std::map<uint64_t, std::shared_ptr<Ground>>;   // pieces that are pressed down now
float pitAt(const Hollow& w, float x, float y, bool exact) {  // how much higher the ground is there
    x -= w.x, y -= w.y;
    const float X = x, Y = y, r = w.r, seed = w.seed;
    float t = 0;
    const float l = std::clamp(x * w.dx + y * w.dy, w.from, w.to);
    if (std::hypot(x - l * w.dx, y - l * w.dy) > 1.7f * r) return 0;
    across(w, &x, &y, &t);
    const float d = std::sqrt(x * x + y * y);
    if (d > 1.7f * r) return 0;
    t *= 0.22f;  // its edge winds along its length as well
    const float a = std::atan2(y, x), c = std::cos(a), s = std::sin(a), k = r * (1 + 0.13f * noise(c * 1.5f + t, s * 1.5f, seed) + (exact ? 0.05f * noise(c * 5 + 3 * t, s * 5, seed + 3) : 0.f)), q = d / k;
    float h = q < 1 ? -w.deep * std::pow(1 - q * q, 0.62f) : 0;
    const float e = (q - 1.08f) / 0.17f, big = std::min(1.f, 0.25f + r / 7);
    h += big * (exact ? 0.22f + 0.20f * noise(X * 0.9f, Y * 0.9f, seed + 5) + 0.10f * noise(X * 2.3f, Y * 2.3f, seed + 6) : 0.16f) * std::exp(-e * e);   // what was thrown out lies round it
    if (exact && q < 1.35f) h += big * (0.10f * noise(X * 1.3f, Y * 1.3f, seed + 9) + 0.05f * noise(X * 3.1f, Y * 3.1f, seed + 11)) * (1 - smooth(0.95f, 1.35f, q));
    return h;
}
bool whole(const Ground& g, bool ours);
bool press(uint64_t piece, const std::vector<Hollow>& holes, Ground* g, Sheet* sheet, const std::vector<Hollow>& dirty) {  // makes the new insides of a piece; nothing is changed yet
    const uint32_t points = at<uint32_t>(piece + 0xD0);
    const uint64_t tree = ptr(piece + 0x130), nodes = ptr(tree + 0x50);
    const uint32_t n = at<uint32_t>(tree + 0x58);
    if (!points || points > 65535 || !n || n > 200000 || !nodes) return false;
    std::vector<int16_t> pt(size_t(points) * 3), nd(size_t(n) * 8);
    float step[3], from[3], ts[3], tm[3];
    {
        std::lock_guard<std::mutex> l(g_ownLock);
        if (!peek(ptr(piece + 0xB0), pt.data(), pt.size() * 2) || !peek(nodes, nd.data(), nd.size() * 2) || !peek(piece + 0x90, step, 12) || !peek(piece + 0xA0, from, 12) || !peek(tree + 0x40, ts, 12) || !peek(tree + 0x20, tm, 12)) return false;
        for (int i = 0; i < 5; ++i) g->wasTree[i] = at<float>(tree + 8 + 0x10 * uint64_t(i));
        const auto it = g_ownGround.find(piece);
        if (it != g_ownGround.end() && whole(*it->second, true)) {
            const Ground& o = *it->second;
            pt = o.wasPt, nd = o.wasNd, step[2] = o.wasStep, from[2] = o.wasMid, memcpy(g->wasTree, o.wasTree, sizeof o.wasTree), tm[2] = o.wasTree[2], ts[2] = o.wasTree[4];
        }
    }
    g->wasPt = pt, g->wasNd = nd;
    std::vector<float> z(points), was(points);
    float lo = 1e9f, hi = -1e9f;
    int in = 0;
    for (uint32_t i = 0; i < points; ++i) {
        z[i] = was[i] = float(pt[i * 3 + 2]) * step[2] + from[2];
        if (const float h = hollows(holes, float(pt[i * 3]) * step[0] + from[0], float(pt[i * 3 + 1]) * step[1] + from[1], z[i], false); h != 0) z[i] += h, ++in;
        lo = std::fmin(lo, z[i]), hi = std::fmax(hi, z[i]);
    }
    if (!in) return false;
    if (const uint32_t sides = at<uint32_t>(piece + 0xD4); sheet && sides && sides < 60000) {
        std::vector<uint16_t> poly(size_t(sides) * 8);
        if (peek(ptr(piece + 0x88), poly.data(), poly.size() * 2)) for (uint32_t k = 0; k < sides; ++k) {
            const uint16_t* q = &poly[size_t(k) * 8];
            if (q[1] >> 8 || q[2] >= points || q[3] >= points || q[4] >= points) continue;
            Sheet::Side s{};
            Box b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
            for (int c = 0; c < 3; ++c) {
                const uint32_t v = q[2 + c];
                s.c[c] = {float(pt[v * 3]) * step[0] + from[0], float(pt[v * 3 + 1]) * step[1] + from[1], was[v]}, s.by[c] = z[v] - was[v];
                const float e[3] = {s.c[c].x, s.c[c].y, s.c[c].z};
                for (int d = 0; d < 3; ++d) b.lo[d] = std::fmin(b.lo[d], e[d]), b.hi[d] = std::fmax(b.hi[d], e[d]);
            }
            s.dirty = any(dirty, b);
            if (s.dirty || any(holes, b)) sheet->add(s);
        }
    }
    lo -= 0.05f, hi += 0.05f;
    const float mid = (lo + hi) / 2, by = (hi - lo) / 2 / 32700;
    for (uint32_t i = 0; i < points; ++i) pt[i * 3 + 2] = int16_t(std::lround((z[i] - mid) / by));
    for (uint32_t i = 0; i < n; ++i) {
        int16_t* b = &nd[size_t(i) * 8];
        float a = float(b[2]) * ts[2] + tm[2], c = float(b[5]) * ts[2] + tm[2];
        const Box q{{float(b[0]) * ts[0] + tm[0], float(b[1]) * ts[1] + tm[1], a}, {float(b[3]) * ts[0] + tm[0], float(b[4]) * ts[1] + tm[1], c}};
        float deep = 0;
        for (const Hollow& h : holes) if (h.deep > deep && h.in(q.lo, q.hi)) deep = h.deep;
        if (deep > 0) a -= deep + 0.1f, c += 0.35f;
        b[2] = int16_t(std::clamp(std::floor((a - mid) / by) - 1, -32768.f, 32767.f)), b[5] = int16_t(std::clamp(std::ceil((c - mid) / by) + 1, -32768.f, 32767.f));
    }
    g->piece = piece, g->points = ptr(piece + 0xB0), g->tree = tree, g->nodes = nodes;
    g->step = by, g->mid = mid, g->wasStep = step[2], g->wasMid = from[2];
    const float five[5] = {lo, hi, mid, 1 / by, by};
    memcpy(g->tree5, five, sizeof five);
    g->pt = std::move(pt), g->nd = std::move(nd);
    return true;
}
void put4(uint64_t a, float v) { __try { *reinterpret_cast<volatile float*>(a) = v; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
bool fillIn(uint64_t a, const std::vector<int16_t>& v) { __try { memcpy(reinterpret_cast<void*>(a), v.data(), v.size() * 2); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool whole(const Ground& g, bool ours) { return is(g.piece, kPiece5) && ptr(g.piece + 0xB0) == g.points && ptr(g.piece + 0x130) == g.tree && ptr(g.tree + 0x50) == g.nodes && at<float>(g.piece + 0x98) == (ours ? g.step : g.wasStep) && at<float>(g.piece + 0xA8) == (ours ? g.mid : g.wasMid); }
// Only what's in its lists is written over, there's as much of it as before. No pointer of its own is changed: when the game puts the piece away it frees them, and one that isn't
// its own stops it altogether. Nor its box, by which the game knows where it is.
void write(const Ground& g, bool ours) {
    if (!whole(g, !ours)) return;
    for (int i = 0; i < 5; ++i) put4(g.tree + 8 + 0x10 * uint64_t(i), ours ? g.tree5[i] : g.wasTree[i]);
    fillIn(g.nodes, ours ? g.nd : g.wasNd), fillIn(g.points, ours ? g.pt : g.wasPt);
    put4(g.piece + 0x98, ours ? g.step : g.wasStep), put4(g.piece + 0xA8, ours ? g.mid : g.wasMid);
}
void lay(const std::shared_ptr<Ground>& g) { std::lock_guard<std::mutex> l(g_ownLock); write(*g, true); if (whole(*g, true)) g_ownGround[g->piece] = g; }
void liftUp(const std::shared_ptr<Ground>& g) {
    std::lock_guard<std::mutex> l(g_ownLock);
    write(*g, false);
    const auto it = g_ownGround.find(g->piece);
    if (it != g_ownGround.end() && it->second == g) g_ownGround.erase(it);
}
// The blocks the pieces are loaded in: each begins with one, so only the first word of every 4 KB is looked at. Begun as soon as an aircraft touches down, long before it lies still.
// Only the game's own memory (it has fixed places, the same in 0.8.1 and the native 0.9.1): reading the launcher's as well was 12 GB instead of 4, and touched what it was giving back
// to the graphics card in that moment.
const uint64_t kGameFrom = 0xD00000000, kGameTo = 0x1000000000;
struct Scout { std::mutex lock; std::vector<uint64_t> blocks; double at = -1e9; };
auto& g_scout = *new Scout;
void lookForBlocks(double notBefore) {
    std::lock_guard<std::mutex> l(g_scout.lock);
    if (g_scout.at >= notBefore) return;
    const double t0 = now();
    const uint64_t want = base() + kPieces;
    struct Part { uint64_t from, to; };
    std::vector<Part> parts;
    MEMORY_BASIC_INFORMATION m{};
    for (uint64_t a = kGameFrom; a < kGameTo && VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m); a = reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || m.Protect != PAGE_READWRITE || m.RegionSize < 0x1000) continue;
        const uint64_t from = std::max(kGameFrom, reinterpret_cast<uint64_t>(m.BaseAddress)), to = std::min(kGameTo, reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize);
        for (uint64_t p = from; p < to; p += 0x1000000) parts.push_back({p, std::min<uint64_t>(p + 0x1000000, to)});
    }
    std::atomic<size_t> next{0};
    std::mutex add;
    std::vector<uint64_t> found;
    const auto work = [&] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        std::vector<uint64_t> mine;
        for (size_t i; (i = next.fetch_add(1)) < parts.size();)
            for (uint64_t p = parts[i].from; p < parts[i].to; p += 0x1000) {
                uint64_t v = 0;
                if (!peek(p, &v, 8)) break;
                if (v == want && at<uint8_t>(p + 0x10) == 6) mine.push_back(p);
            }
        std::lock_guard<std::mutex> l2(add);
        found.insert(found.end(), mine.begin(), mine.end());
    };
    std::thread t[2];
    for (auto& x : t) x = std::thread(work);
    for (auto& x : t) x.join();
    g_scout.blocks.swap(found), g_scout.at = t0;
    logf("pit: %zu blocks of ground in %.0f ms", g_scout.blocks.size(), (now() - t0) * 1000);
#ifdef LAB
    {   // where they are, and how much was read for it
        size_t all = 0;
        for (const Part& p : parts) all += p.to - p.from;
        std::map<uint64_t, std::pair<int, size_t>> by;
        for (uint64_t b : g_scout.blocks) if (VirtualQuery(reinterpret_cast<void*>(b), &m, sizeof m)) ++by[reinterpret_cast<uint64_t>(m.AllocationBase)].first;
        for (uint64_t a = 0x100000; VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m); a = reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize)
            if (const auto i = by.find(reinterpret_cast<uint64_t>(m.AllocationBase)); i != by.end() && m.State == MEM_COMMIT && m.Protect == PAGE_READWRITE) i->second.second += m.RegionSize;
        logf("scan: %zu MB read, %zu allocations hold them", all >> 20, by.size());
        int n = 0;
        for (const auto& [k, v] : by) if (++n < 14) logf("scan: at %llX: %d blocks, %zu MB in it", (unsigned long long)k, v.first, v.second >> 20);
        if (!g_scout.blocks.empty()) { const auto lh = std::minmax_element(g_scout.blocks.begin(), g_scout.blocks.end()); logf("scan: from %llX to %llX", (unsigned long long)*lh.first, (unsigned long long)*lh.second); }
    }
#endif
}
void scout(double old = 0) { const double t = now() - old; std::thread([t] { lookForBlocks(t); }).detach(); }
void findFelt(const std::vector<Hollow>& holes, const std::vector<Hollow>& dirty, double notBefore, std::vector<std::shared_ptr<Ground>>* out, Sheet* sheet) {
    lookForBlocks(notBefore);
    std::vector<uint64_t> blocks;
    { std::lock_guard<std::mutex> l(g_scout.lock); blocks = g_scout.blocks; }
    const uint64_t want = base() + kPieces;
    for (uint64_t p : blocks) {
        uint64_t v = 0;
        Box b;
        if (!peek(p, &v, 8) || v != want || at<uint8_t>(p + 0x10) != 6) continue;
        const int n = at<uint16_t>(p + 0x98);
        const uint64_t list = ptr(p + 0x70), uses = ptr(p + 0x88);
        if (!peek(p + 0x20, b.hi, 12) || !peek(p + 0x30, b.lo, 12) || n < 1 || n > 1024 || !list || !uses || !any(dirty, b)) continue;
        for (int i = 0; i < n; ++i) {
            const uint64_t c = ptr(list + 8 * uint64_t(i));
            if (!is(c, kPiece5) || !(at<uint8_t>(uses + 16 * uint64_t(i)) & 2) || !peek(c + 0x20, b.hi, 12) || !peek(c + 0x30, b.lo, 12) || !any(dirty, b) || !any(holes, b)) continue;
            auto g = std::make_shared<Ground>();
            g->box = b;
            if (press(c, holes, g.get(), sheet, dirty)) out->push_back(std::move(g));
        }
    }
}
void findSeen(const std::vector<Hollow>& holes, const std::vector<Hollow>& dirty, std::vector<Square>* out, const std::vector<uint64_t>& have, const std::shared_ptr<const Sheet>& sheet) {
    const uint64_t list = ptr(base() + kMapList), first = ptr(list);
    const uint32_t size = at<uint32_t>(list + 8), n = at<uint32_t>(list + 0xC);
    if (!first || size != 0xE0 || n > 200000) { logf("pit: the map's list isn't the way it's known"); return; }
    for (uint32_t i = 0; i < n; ++i) {
        const uint64_t e = first + uint64_t(i) * size, d = is(e, kMapThing) ? ptr(e + 0x28) : 0;
        uint64_t m = d ? ptr(d + 8) : 0;
        if (!m || std::find(have.begin(), have.end(), d) != have.end()) continue;
        { std::lock_guard<std::mutex> l(g_ownLock); const auto it = g_ownModels.find(m); if (it != g_ownModels.end()) m = it->second; }
        if (!is(m, kModel)) continue;
        struct { float m[12]; float at[3]; int16_t sq[2]; } u;
        Box b;
        if (!peek(d + 0x40, &u, sizeof u) || !peek(m + 0x30, b.lo, 12) || !peek(m + 0x40, b.hi, 12) || std::fabs(u.m[0] - 1) + std::fabs(u.m[5] - 1) + std::fabs(u.m[10] - 1) > 0.001f) continue;
        const float o[3] = {u.at[0] + 32.f * u.sq[0], u.at[1] + 32.f * u.sq[1], u.at[2]};
        if (b.hi[0] - b.lo[0] > 200) continue;
        for (int k = 0; k < 3; ++k) b.lo[k] += o[k], b.hi[k] += o[k];
        const bool slopes = sheet && !g_oldRim && sheet->in(b.lo, b.hi, &holes == &dirty);  // no hollow in it, but what one stands on slopes down to one
        if (!any(dirty, b) && !slopes) continue;
        auto w = std::make_unique<Wreck>();
        for (Hollow h : holes) if (h.in(b.lo, b.hi)) h.x -= o[0], h.y -= o[1], h.z -= o[2], w->shape.holes.push_back(h);
        if (w->shape.holes.empty() && !slopes) continue;
        w->shape.sheet = sheet, w->shape.corner = {o[0], o[1], o[2]};
        w->draw = d, w->known = true;
        w->infos.push_back(m);
        w->shape.pit = true;
        out->push_back({std::move(w), b});
    }
}
void makeAll(std::vector<Square>& all) {
    std::atomic<size_t> next{0};
    const auto work = [&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); for (size_t i; (i = next.fetch_add(1)) < all.size();) make(all[i].w.get()); };
    std::thread t[2];
    for (auto& x : t) x = std::thread(work);
    work();
    for (auto& x : t) x.join();
}
void show(const Square& s) {
    const Copy& c = *s.w->copies[0];
    { std::lock_guard<std::mutex> l(g_ownLock); g_ownModels[c.newModel] = c.model; }
    put(s.w->draw + 8, c.newModel);
}
void hide(const Square& s) { for (auto& c : s.w->copies) if (c->newModel && ptr(s.w->draw + 8) == c->newModel) put(s.w->draw + 8, c->model); }
void freeSquare(Wreck& w) {
    { std::lock_guard<std::mutex> l(g_ownLock); for (auto& c : w.copies) g_ownModels.erase(c->newModel); }
    for (IUnknown* u : w.later) u->Release();
    w.later.clear(), giveBack(&w.views);
    if (w.card.what) (*reinterpret_cast<unsigned long(__stdcall***)(void*)>(w.card.what))[2](w.card.what);
    w.card.what = nullptr;
}
void fill(Pit* p) {  // the ground as it was; what it needed goes a little later
    for (const auto& g : p->felt) liftUp(g);
    p->felt.clear();
    for (const Square& s : p->seen) hide(s);
    p->state = 3, p->freeAt = now() + 5;
}
int g_pitId = 0;
void begin(std::unique_ptr<Pit> t) {
    Pit* p = t.get();
    p->id = ++g_pitId, p->asked = now();
    g_pits.push_back(std::move(t));
    p->by = std::thread([p] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        const double t0 = now();
        std::vector<Hollow> solid;
        for (const Hollow& h : p->holes) if (h.solid) solid.push_back(h);
        // Again since it wasn't found: the ground has come since the last look, so another look (it took ten seconds more with the old one).
        const double since = p->asked - (p->tries ? 1 : 12);
        auto sheet = std::make_shared<Sheet>();
        std::vector<std::shared_ptr<Ground>> shaped;
        findFelt(p->holes, p->holes, since, &shaped, sheet.get());
        for (auto& s : sheet->sides) { Box b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}}; for (const P& c : s.c) { const float e[3] = {c.x, c.y, c.z}; for (int d = 0; d < 3; ++d) b.lo[d] = std::fmin(b.lo[d], e[d]), b.hi[d] = std::fmax(b.hi[d], e[d]); } s.dirty = any(p->dirty, b); }
        if (solid.size() == p->holes.size()) { for (auto& g : shaped) if (any(p->dirty, g->box)) p->felt.push_back(std::move(g)); }
        else if (!solid.empty()) findFelt(solid, p->dirty, since, &p->felt, nullptr);
        if (!sheet->sides.empty()) p->sheet = sheet;
        findSeen(p->holes, p->dirty, &p->seen, {}, p->sheet);
        const double t1 = now();
        makeAll(p->seen);
        const double t2 = now();
        int points = 0; size_t bytes = 0;
        for (auto& s : p->seen) points += s.w->points, bytes += s.w->bytes;
        logf("pit: %zu hollows, at %.1f %.1f: %zu pieces to stand on, %zu squares seen (found in %.0f ms, made in %.0f), %.0f ms in all, %d points, %.1f MB", p->holes.size(), p->holes.back().x, p->holes.back().y, p->felt.size(), p->seen.size(), (t1 - t0) * 1000, (t2 - t1) * 1000, (now() - t0) * 1000, points, double(bytes) / 1048576);
        p->points = points;
        p->state = 1;
    });
}
float apart(const Hollow& a, const Hollow& b) {  // between their boxes
    const auto side = [](float a0, float a1, float b0, float b1) { return std::max(0.f, std::max(std::min(b0, b1) - std::max(a0, a1), std::min(a0, a1) - std::max(b0, b1))); };
    const auto e = [](const Hollow& h, float t, bool y) { return y ? h.y + h.dy * t : h.x + h.dx * t; };
    return std::max(side(e(a, a.from, false), e(a, a.to, false), e(b, b.from, false), e(b, b.to, false)), side(e(a, a.from, true), e(a, a.to, true), e(b, b.from, true), e(b, b.to, true)));
}
constexpr size_t kMostHollows = 14;  // a big airliner makes five: its belly and its engines
// One more, or the same (by its id) longer than before. Those near it that are there stay until it can be shown together with them.
void dig(const std::vector<Hollow>& all) {
    auto t = std::make_unique<Pit>();
    t->dirty = all;
    const auto mine = [&](const Hollow& o) { for (const Hollow& h : all) if (h.id == o.id) return true; return false; };
    for (auto& p : g_pits) {
        if (p->dead || (p->state == 3 && p->tries > 60)) continue;
        bool near2 = false;
        for (const Hollow& o : p->holes) for (const Hollow& h : all) near2 = near2 || o.id == h.id || apart(o, h) < 150;
        if (!near2) continue;
        for (const Hollow& o : p->holes) if (mine(o)) t->dirty.push_back(o); else t->holes.push_back(o);
        if (p->state == 2) t->from.push_back(p->id);
        else {
            for (const Hollow& o : p->state == 3 && p->from.empty() ? p->holes : p->dirty) if (!mine(o)) t->dirty.push_back(o);
            t->from.insert(t->from.end(), p->from.begin(), p->from.end());
        }
        p->dead = p->state != 2;
    }
    std::sort(t->from.begin(), t->from.end()), t->from.erase(std::unique(t->from.begin(), t->from.end()), t->from.end());
    std::sort(t->holes.begin(), t->holes.end(), [](const Hollow& a, const Hollow& b) { return a.id < b.id; });
    t->holes.insert(t->holes.end(), all.begin(), all.end());
    while (t->holes.size() > kMostHollows) t->dirty.push_back(t->holes.front()), t->holes.erase(t->holes.begin());  // the oldest goes
    begin(std::move(t));
}
void dig(const Hollow& h) { dig(std::vector<Hollow>{h}); }
bool busy(int id) { for (auto& p : g_pits) if (!p->dead && (p->state == 0 || p->state == 1)) for (const Hollow& h : p->holes) if (h.id == id) return true; return false; }
bool there(const Pit& p) {
    for (const auto& g : p.felt) if ((g_pitOnly & 1) && !whole(*g, true)) return false;
    return true;
}
void keepUp(Pit* p, double t, float away) {
    if (!(g_pitOnly & 2)) return;
    for (size_t i = 0; i < p->seen.size();) {
        Wreck& w = *p->seen[i].w;
        const uint64_t now2 = ptr(w.draw + 8);
        if (now2 == w.copies[0]->newModel) { ++i; continue; }
        if (now2 == w.copies[0]->model && is(now2, kModel)) { show(p->seen[i]); ++i; continue; }  // the game's own again
        p->old.push_back({t + 5, std::move(p->seen[i])});
        p->seen.erase(p->seen.begin() + ptrdiff_t(i));
    }
    if (p->looking == 2) {
        if (p->by.joinable()) p->by.join();
        int n = 0;
        for (Square& s : p->fresh) {
            Wreck& w = *s.w;
            const bool good = w.state == 1 && !w.copies.empty() && is(w.copies[0]->model, kModel) && ptr(w.draw + 8) == w.copies[0]->model;
            if (good) show(s), w.laterAt = t + 5, p->seen.push_back(std::move(s)), ++n;
            else p->old.push_back({t + 5, std::move(s)});
        }
#ifdef LAB
        if (n || !p->fresh.empty()) logf("pit: %d of %zu new squares, now %zu", n, p->fresh.size(), p->seen.size());
#endif
        p->fresh.clear(), p->looking = 0, p->nextLook = t + 0.7;
    }
    if (p->looking == 0 && t > p->nextLook && away < 1500) {
        p->looking = 1;
        std::vector<uint64_t> have;
        for (auto& s : p->seen) have.push_back(s.w->draw);
        p->by = std::thread([p, have, holes = p->holes, sheet = p->sheet] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            findSeen(holes, holes, &p->fresh, have, sheet);
            for (Square& s : p->fresh) make(s.w.get());
            p->looking = 2;
        });
    }
    for (auto& s : p->seen) if (Wreck& w = *s.w; !w.later.empty() && w.laterAt > 0 && t > w.laterAt) { for (IUnknown* u : w.later) u->Release(); w.later.clear(); }
#ifdef LAB
    static double look = 0;
    if (t > look) { look = t + 0.3; for (auto& s : p->seen) if (!s.w->copies.empty() && !s.w->copies[0]->first.empty()) if (drift(*s.w, "square")) s.w->copies[0]->first.clear(); }  // said once
#endif
    for (size_t i = 0; i < p->old.size();) if (t > p->old[i].first) freeSquare(*p->old[i].second.w), p->old.erase(p->old.begin() + ptrdiff_t(i)); else ++i;
}
std::function<void(const Hollow&)> g_dug;  // called for each once it's there, for good
bool swapIn(Pit* p, double t, float away) {  // all at once: what's seen is what's felt
    std::vector<Pit*> olds;
    for (int id : p->from) {
        Pit* o = nullptr;
        for (auto& q : g_pits) if (q->id == id && q->state == 2) o = q.get();
        if (!o) { logf("pit: the ground there has changed meanwhile"); p->dirty = p->holes, p->from.clear(); return false; }
        olds.push_back(o);
    }
    const auto fits = [&olds](const Square& s) {
        const Wreck& w = *s.w;
        if (w.state != 1 || w.copies.empty() || !is(w.copies[0]->model, kModel)) return false;
        const uint64_t is2 = ptr(w.draw + 8);
        if (is2 == w.copies[0]->model) return true;
        for (Pit* o : olds) for (const Square& q : o->seen) if (q.w->draw == w.draw && q.w->copies[0]->newModel == is2 && q.w->copies[0]->model == w.copies[0]->model) return true;
        return false;
    };
    int fit = 0;
    for (const Square& s : p->seen) if (fits(s)) fit += s.w->points;  // some the game may have changed meanwhile: the new ones follow
    bool solid = false;
    for (const Hollow& h : p->dirty) for (const Hollow& o : p->holes) solid = solid || (o.id == h.id && o.solid);
    p->eyes = solid && p->felt.empty() && away > 200;
    bool good = fit > 0 && (!solid || !p->felt.empty() || p->eyes);
    for (const auto& g : p->felt) {
        bool ok = whole(*g, false);
        for (Pit* o : olds) for (const auto& q : o->felt) ok = ok || (q->piece == g->piece && whole(*q, true));
        good = good && ok;
    }
    // Just come back, only the coarse ground may be loaded yet, or a part of it: made from that, one would sink into ground that looks flat.
    if (!good || (away < 200 && float(fit) < 0.25f * float(p->full))) { logf("pit: not made (%zu and %zu)%s", p->felt.size(), p->seen.size(), good ? ", the ground isn't all there yet" : ""); return false; }
    std::vector<Square> mine;
    for (Square& s : p->seen) if (fits(s)) mine.push_back(std::move(s)); else p->old.push_back({t + 5, std::move(s)});
    const std::vector<std::shared_ptr<Ground>> laid = p->felt;
    p->seen.clear();
    for (Pit* o : olds) {
        for (const auto& g : o->felt) if (any(p->dirty, g->box)) liftUp(g); else p->felt.push_back(g);
        o->felt.clear();
        const auto again = [&mine](const Square& s) { for (const Square& q : mine) if (q.w->draw == s.w->draw) return true; return false; };
        for (Square& s : o->seen) if (any(p->dirty, s.box) || again(s)) hide(s), p->old.push_back({t + 5, std::move(s)}); else p->seen.push_back(std::move(s));
        o->seen.clear();
        o->dead = true, o->state = 3, o->freeAt = t + 5;
        for (const Hollow& h : o->holes) if (h.told) for (Hollow& q : p->holes) if (q.id == h.id && h.solid) q.told = true;
    }
    if (g_pitOnly & 1) for (const auto& g : laid) lay(g);
    if (g_pitOnly & 2) for (Square& s : mine) show(s), s.w->laterAt = t + 5;
    for (Square& s : mine) p->seen.push_back(std::move(s));
    int all = 0;
    for (const Square& s : p->seen) all += s.w->points;
    p->state = 2, p->full = std::max(p->full, all), p->next = t + 5;
    logf("pit: there, %.2f s after it was asked for", t - p->asked);
    for (Hollow& h : p->holes) if (h.solid && !h.told && !p->eyes) { h.told = true; if (g_dug) g_dug(h); }
    return true;
}
void pits() {
    const double t = now();
    static double look = 0;
    const bool slow = t > look;
    if (slow) look = t + 0.5;
    int n = 0;
    for (auto& p : g_pits) n += p->state == 2;
    const Vector3 me2 = pos(me());
    for (size_t i = 0; i < g_pits.size(); ++i) {
        Pit* p = g_pits[i].get();
        float away = 1e9f;
        for (const Hollow& h : p->holes) { const float l = h.along(me2.x, me2.y); away = std::min(away, std::hypot(h.x + h.dx * l - me2.x, h.y + h.dy * l - me2.y)); }
        if (p->state == 1) {
            if (p->by.joinable()) p->by.join();
            if (p->dead || !swapIn(p, t, away)) p->felt.clear(), p->state = 3, p->next = t + (p->tries ? std::min(20, 2 * p->tries) : 0.5), p->freeAt = t + 0.4, p->tries = !p->full && p->tries >= 5 ? 99 : p->tries;  // nothing was changed; one that never came about is given up, the others wait longer each time
        } else if (p->state == 2 && slow) {
            keepUp(p, t, away);
            // Some hundred metres off the game puts away what one stands on there, not what one sees: it stays to be seen, and is made anew only for who comes near.
            if (n <= 3 && away < 180 && t > p->next && (p->eyes || !there(*p))) {  // what's seen stays until the new one takes its place, all at once
                p->next = t + 6;
                bool under = false;
                for (auto& o : g_pits) if (o->id > p->id && !o->dead) for (const Hollow& h : o->holes) for (const Hollow& k : p->holes) under |= h.id == k.id;
                if (under) continue;  // that's on its way
                auto q = std::make_unique<Pit>();
                q->holes = p->holes, q->dirty = p->holes, q->from = {p->id}, q->full = 0;
                begin(std::move(q));
                return;
            }
            if (n > 3) {  // too many, or the game let go of a part of it: then all of it goes, and it's made again when you come back
                p->tries = 99, --n;
                fill(p), p->from.clear(), p->dirty = p->holes, p->next = t + 3;
            }
        } else if (p->state == 3 && slow) {
            if (p->freeAt && t > p->freeAt && p->looking != 1) {
                p->freeAt = 0;
                if (p->by.joinable()) p->by.join();
                for (Square& s : p->seen) freeSquare(*s.w);
                for (Square& s : p->fresh) freeSquare(*s.w);
                for (auto& s : p->old) freeSquare(*s.second.w);
                p->seen.clear(), p->fresh.clear(), p->old.clear();
            }
            for (auto& o : g_pits) if (!p->dead && !o->dead && o->id > p->id) for (const Hollow& h : o->holes) for (const Hollow& k : p->holes) if (h.id == k.id) p->dead = true;  // a later one has them
            if (!p->freeAt && (p->dead || p->tries > 60)) { g_pits.erase(g_pits.begin() + ptrdiff_t(i)); return; }
            if (!p->freeAt && t > p->next && away < 1500) {
                auto q = std::make_unique<Pit>();
                q->holes = p->holes, q->dirty = p->dirty, q->from = p->from, q->full = p->from.empty() ? p->full : 0, q->tries = p->tries + 1;
                g_pits.erase(g_pits.begin() + ptrdiff_t(i));
                begin(std::move(q));
                return;
            }
        }
    }
}
