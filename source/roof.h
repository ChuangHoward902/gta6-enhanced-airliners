// One can climb and fall through the openings: what the hull is made of for whoever walks on it. Included by wreck.h, in its namespace.
//
// The game's object +0x38 -> +8 -> +0x20: many pieces in one (type 6): +0x70 where each piece is, +0x78 how each lies (4 x 4 floats, the place in the last row), +0x88 what each
// is for (16 bytes: first 80 what people stand on), +0x98 how many. That list is each aircraft's own; the pieces belong to all of its kind and count who uses them (+0x3C).
// So a wreck gets pieces of its own in the list, which never go away by themselves.
//   a piece (0x130 bytes): +0x10 what it is (4: polygons), +0x20 and +0x30 its box, +0x40 and +0x50 middles, +0x88 polygons (8 x 16 bits, corners the 3rd to 5th),
//   +0x90 a step, +0xA0 from where, +0xB0 points (3 x 16 bits), +0xD0 points, +0xD4 polygons
#pragma once
struct Swap { uint64_t at, was, now; };
uint8_t* kept(size_t n) {  // stays for good: the game may look at it as long as it runs
    auto* p = static_cast<uint8_t*>(_aligned_malloc(n, 64));
    if (p) memset(p, 0, n);
    return p;
}
uint8_t* ownPiece(uint64_t piece) {
    const size_t size = at<uint8_t>(piece + 0x10) == 5 ? 0x1C0 : 0x130;  // where its tree is comes after (+0x130)
    uint8_t* p = kept(size);
    if (p && !peek(piece, p, size)) return nullptr;
    if (p) { const uint32_t many = 0x10000000; memcpy(p + 0x3C, &many, 4); }
    return p;
}
int g_tell = 0;  // 1: says what each part became
int openMesh(uint64_t place, const Place& lie, const Shape& s, std::vector<Swap>* done) {  // whatever of it is overhead in the openings goes; type 5 is the same with a tree to search it
    const uint64_t c = ptr(place);
    const uint32_t points = at<uint32_t>(c + 0xD0), sides = at<uint32_t>(c + 0xD4);
    if (sides < 2 || sides > 60000 || points > 60000) return 0;
    std::vector<uint16_t> poly(size_t(sides) * 8);
    std::vector<int16_t> pt(size_t(points) * 3);
    float step[3], from[3];
    if (!peek(ptr(c + 0x88), poly.data(), poly.size() * 2) || !peek(ptr(c + 0xB0), pt.data(), pt.size() * 2) || !peek(c + 0x90, step, 12) || !peek(c + 0xA0, from, 12)) return 0;
    const auto where = [&](uint16_t v) {
        const float x = float(pt[v * 3u]) * step[0] + from[0], y = float(pt[v * 3u + 1]) * step[1] + from[1], z = float(pt[v * 3u + 2]) * step[2] + from[2];
        return P{lie.at.x + x * lie.x.x + y * lie.y.x + z * lie.z.x, lie.at.y + x * lie.x.y + y * lie.y.y + z * lie.z.y, lie.at.z + x * lie.x.z + y * lie.y.z + z * lie.z.z};
    };
    std::vector<uint8_t> gone(sides, 0);
    int good = -1, many = 0;
    for (uint32_t j = 0; j < sides; ++j) {
        const uint16_t* q = &poly[size_t(j) * 8];
        if (const int kind = q[1] >> 8) {  // not a triangle: 1 a ball, 2 a rod with round ends, 4 a cylinder (from the 1st to the 5th; between them how thick), 3 a box (four corners, 3rd to 6th)
            P e{};
            int n = 0;
            for (int k : kind == 3 ? std::vector<int>{2, 3, 4, 5} : kind == 1 ? std::vector<int>{0} : std::vector<int>{0, 4}) if (q[k] < points) { const P w = where(q[k]); e.x += w.x, e.y += w.y, e.z += w.z, ++n; }
            if (!n) continue;
            e = {e.x / float(n), e.y / float(n), e.z / float(n)};
            if (e.z < s.zc + 0.55f * s.r) continue;
            const float up = e.z - s.zc, k = s.r / std::sqrt(e.x * e.x + up * up);
            if (s.edge({e.x * k, e.y, s.zc + up * k}) < 0.25f) gone[j] = 1, ++many;
            continue;
        }
        if (q[2] >= points || q[3] >= points || q[4] >= points) continue;
        const P a = where(q[2]), b = where(q[3]), d = where(q[4]);
        int in = 0;
        for (int u = 0; u <= 4; ++u) for (int v = 0; v <= 4 - u; ++v) {
            const float x = float(u) / 4, y = float(v) / 4, z = 1 - x - y;
            const P e{a.x * z + b.x * x + d.x * y, a.y * z + b.y * x + d.y * y, a.z * z + b.z * x + d.z * y};
            // whatever is over the upper deck's heads there
            if (e.z < s.zc + 0.42f * s.r) continue;
            const float up = std::fmax(0.1f, e.z - s.zc), k = s.r / std::sqrt(e.x * e.x + up * up);
            in += s.edge({e.x * k, e.y, s.zc + up * k}) < 0.25f;
        }
        const P e{(a.x + b.x + d.x) / 3, (a.y + b.y + d.y) / 3, (a.z + b.z + d.z) / 3};
        const float up = e.z - s.zc, k = s.r / std::sqrt(e.x * e.x + up * up + 0.01f);
        if (in >= 6 || s.hangs(a, b, d) || (up > 0.55f * s.r && s.edge({e.x * k, e.y, s.zc + up * k}) < 0)) gone[j] = 1, ++many; else if (good < 0) good = int(j);
    }
    if (!many || good < 0) return 0;
    uint8_t *p = ownPiece(c), *own2 = kept(poly.size() * 2 + 64);
    if (!p || !own2) return 0;
    for (uint32_t j = 0; j < sides; ++j) if (gone[j]) memcpy(&poly[size_t(j) * 8], &poly[size_t(good) * 8], 16);
    memcpy(own2, poly.data(), poly.size() * 2);
    const uint64_t a = reinterpret_cast<uint64_t>(own2);
    memcpy(p + 0x88, &a, 8);
    if (!put(place, reinterpret_cast<uint64_t>(p))) return 0;
    done->push_back({place, c, reinterpret_cast<uint64_t>(p)});
    logf("roof: a mesh keeps %u of %u sides", sides - unsigned(many), sides);
    return 1;
}
int openRoof(uint64_t object, const Shape& s, std::vector<Swap>* done) {
    const uint64_t all = ptr(ptr(ptr(object + 0x38) + 8) + 0x20);
    if (s.open.empty() || !all || at<uint8_t>(all + 0x10) != 6) return 0;
    const int n = at<uint16_t>(all + 0x98);
    const uint64_t list = ptr(all + 0x70), lies = ptr(all + 0x78), uses = ptr(all + 0x88);
    if (n < 1 || n > 1024 || !list || !lies || !uses) return 0;
    struct Strip { uint64_t from; float a, b, was0, was1, ty; };
    std::vector<Strip> over;       // strips that have no place in the list yet
    std::vector<uint64_t> free;    // places nobody needs any more
    int changed = 0;
    const auto put1 = [&](uint64_t place, uint64_t now) { const uint64_t was = ptr(place); if (put(place, now)) done->push_back({place, was, now}), ++changed; };
    const auto strip = [&](uint64_t place, const Strip& t) {  // the same piece, only as long as from a to b
        uint8_t* p = ownPiece(t.from);
        if (!p) return;
        const float k = (t.b - t.a) / (t.was1 - t.was0), m = t.a - t.ty - k * (t.was0 - t.ty);
        const auto f = [&](int o) -> float& { return *reinterpret_cast<float*>(p + o); };
        f(0x94) *= k;
        for (int o : {0x24, 0x34, 0x44, 0x54, 0xA4}) f(o) = k * f(o) + m;
        put1(place, reinterpret_cast<uint64_t>(p));
    };
    for (int i = 0; i < n; ++i) {
        const uint64_t place = list + 8 * uint64_t(i), c = ptr(place);
        float m[16], hi[3], lo[3];
        const uint8_t use = at<uint8_t>(uses + 16 * uint64_t(i)), inner = at<uint8_t>(uses + 16 * uint64_t(i) + 5);
        if (!c || at<uint8_t>(c + 0x10) != 4 || !peek(lies + 64 * uint64_t(i), m, sizeof m) || !peek(c + 0x20, hi, 12) || !peek(c + 0x30, lo, 12)) continue;
        if (std::fabs(m[0] - 1) + std::fabs(m[5] - 1) + std::fabs(m[10] - 1) > 0.01f || (use != 0x80 && !(use == 0 && inner == 1))) continue;
        for (int k = 0; k < 3; ++k) hi[k] += m[12 + k], lo[k] += m[12 + k];
        if (std::fmax(std::fabs(hi[0]), std::fabs(lo[0])) > 1.25f * s.r || hi[2] < s.zc + 0.55f * s.r || hi[1] - lo[1] < 0.5f * s.r) continue;
        if (lo[2] < s.zc - 0.1f * s.r) {  // the cabin's inside, floors and ceiling in one: only the ceiling under the openings goes
            changed += openMesh(place, Place{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {m[12], m[13], m[14]}}, s, done);
            continue;
        }
        // a sheet of the skin: what the openings leave of it, along the hull
        const float round = std::atan2((hi[0] + lo[0]) / 2, (hi[2] + lo[2]) / 2 - s.zc);
        std::vector<std::pair<float, float>> left{{lo[1], hi[1]}};
        for (const Opening& o : s.open) {
            const float b = std::fabs(round - o.side) / o.across;
            if (b >= 1.05f) continue;
            const float half = o.along * std::pow(std::fmax(0.f, 1 - std::fmin(b, 0.98f) * std::fmin(b, 0.98f) * std::fmin(b, 0.98f)), 1 / 3.f);
            std::vector<std::pair<float, float>> then;
            for (auto& l : left) { if (o.y - half > l.first) then.push_back({l.first, std::fmin(l.second, o.y - half)}); if (o.y + half < l.second) then.push_back({std::fmax(l.first, o.y + half), l.second}); }
            left = then;
        }
        left.erase(std::remove_if(left.begin(), left.end(), [](auto& l) { return l.second - l.first < 0.5f; }), left.end());
        if (left.size() == 1 && left[0].second - left[0].first > (hi[1] - lo[1]) * 0.97f) continue;
        if (left.empty()) free.push_back(place);
        for (size_t k = 0; k < left.size(); ++k) {
            const Strip t{c, left[k].first, left[k].second, lo[1], hi[1], m[13]};
            if (!k) strip(place, t); else over.push_back(t);
        }
        logf("roof: piece %d, %.1f to %.1f, %.2f round: %zu strips left", i, lo[1], hi[1], round, left.size());
    }
    for (uint64_t place : free) {
        if (!over.empty()) {  // lies where that place says
            Strip t = over.back();
            over.pop_back();
            const float ty = at<float>(lies + 64 * ((place - list) / 8) + 52);
            t.a += t.ty - ty, t.b += t.ty - ty;
            strip(place, t);
            continue;
        }
        uint8_t* p = ownPiece(ptr(place));  // nothing left of it: a grain, deep in the hull
        if (!p) continue;
        for (int o : {0x90, 0x94, 0x98}) *reinterpret_cast<float*>(p + o) *= 0.001f;
        put1(place, reinterpret_cast<uint64_t>(p));
    }
    return changed;
}
int openThing(uint64_t body, const Place& at0, const Shape& s, std::vector<Swap>* done) {  // the same for something of the cabin. Its pieces belong to every cabin of the kind
    const uint64_t i = ptr(body + 0x38), a = i ? ptr(i + 8) : 0, all = a ? ptr(a + 0x20) : 0;
    if (!all || s.open.empty() || at<uint8_t>(all + 0x10) != 6) return 0;
    const int n = at<uint16_t>(all + 0x98);
    const uint64_t list = ptr(all + 0x70), lies = ptr(all + 0x78);
    if (n < 1 || n > 256 || !list || !lies) return 0;
    int k = 0;
    for (int j = 0; j < n; ++j) {
        const uint64_t place = list + 8 * uint64_t(j), c = ptr(place);
        float m[16], hi[3], lo[3];
        if (!c || !peek(lies + 64 * uint64_t(j), m, sizeof m) || !peek(c + 0x20, hi, 12) || !peek(c + 0x30, lo, 12)) continue;
        const uint8_t t = at<uint8_t>(c + 0x10);
        if (t != 4 && t != 5) continue;
        const auto turn = [&](const float* v) { return P{v[0] * at0.x.x + v[1] * at0.y.x + v[2] * at0.z.x, v[0] * at0.x.y + v[1] * at0.y.y + v[2] * at0.z.y, v[0] * at0.x.z + v[1] * at0.y.z + v[2] * at0.z.z}; };
        const P o = turn(m + 12);
        const Place lie{turn(m), turn(m + 4), turn(m + 8), {o.x + at0.at.x, o.y + at0.at.y, o.z + at0.at.z}};
        float top = -1e9f;
        for (int q = 0; q < 8; ++q) top = std::fmax(top, lie.at.z + (q & 1 ? hi : lo)[0] * lie.x.z + (q & 2 ? hi : lo)[1] * lie.y.z + (q & 4 ? hi : lo)[2] * lie.z.z);
        if (top < s.zc + 0.42f * s.r) continue;
        k += openMesh(place, lie, s, done);
    }
    return k;
}
void closeRoof(std::vector<Swap>* done) {
    for (const Swap& s : *done) if (ptr(s.at) == s.now) put(s.at, s.was);
    done->clear();
}
