// The airport's fire brigade: when an aircraft has blown up on the ground there, up to five engines (three for a small one) and two ambulances drive out of the
// airport's own fire station, noses to the wreck, and put the fire out in two minutes. The crews of the ambulances run to whoever lies there. Then they drive home.
// Only the vehicles the station has, to one fire at a time; where they can't get to, nobody comes and it burns on. All of it runs in a fiber of its own.
constexpr uint64_t kEngine = 0x9F174535F0776A5Bull;     // firetruk2
constexpr uint64_t kAmbulance = 0x4987C27AFC041E6Dull;  // ambulance2
constexpr double kOutIn = 120;                          // how long they need, from the first water on
constexpr int kHurry = 786468;                       // drives round what's in the way and doesn't wait at the lights

void siren(const Entity& v, BOOL on) { vh::invoke<void>(0x1B9107B9A2DDFF65ull, v, on); }

struct Spot { Vector3 at, aim; int node = -1; bool care = false; };
#ifdef LAB
bool g_flip = false;
#endif
struct Truck {
    Entity v{}, who[2]{}, hurt[2]{};
    Vector3 spot{}, aim{}, last{};
    bool care = false, walked = false, back = false;
    enum { ROAD, FIELD, THERE, AWAY, GONE } state = ROAD;
    double over = 0;  // since when it lies on its side or its roof, 0: it stands
    double since = 0, moved = 0, tried = 0, step = 0;
    int again = 0, jet = 0, spray = 0;
    size_t home = 0;            // whose place in the station
    std::vector<Vector3> path;  // the way there
    std::vector<float> along;   // how far each of its points is
    float gone = 0, asked = 0, ahead = 50, lift = 1.2f, pace = 0;  // how far it is on that way, what it was last told to drive to, how high it stands, how fast it goes
    bool fromField = false;     // it came straight from another fire
    bool slow = false, remote = false;         // too far from you for the game to drive it: goes along the way at the same speed
};

Crash* crashOf(const Entity& v) {
    for (size_t i = g_crashes.size(); i-- > 0;) if (same(g_crashes[i].v, v)) return &g_crashes[i];  // the last one
    return nullptr;
}
float flatTo(Vector3 a, Vector3 b) { return std::hypot(a.x - b.x, a.y - b.y); }
Vector3 eye() { return CAM::GET_FINAL_RENDERED_CAM_COORD(); }
// Whether you could see something as big as a fire engine there.
bool inSight(Vector3 p) {
    const Vector3 e = eye(), top = V(p.x, p.y, p.z + 2.5f);
    if (len(top - e) < 35.f) return true;
    if (!(CAM::IS_SPHERE_VISIBLE(top, 6.f) & 0xFF)) return false;
    alignas(16) uint32_t hit[4] = {}, ent[4] = {};
    alignas(16) float end[4] = {}, n[4] = {};
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(e, top, 1, me(), 7);
    if (h && vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(n), reinterpret_cast<uint64_t>(ent), FALSE) == 2 && (hit[0] & 0xFF))
        return len(V(end[0], end[1], end[2]) - top) < 6.f;  // a wall in between
    return true;
}
std::vector<Vector3> g_cars;  // where vehicles are, looked up now and then
void lookForCars() {
    static std::vector<Entity> all(1024);
    const int n = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
    g_cars.clear();
    for (int i = 0; i < n; ++i) if (ENTITY::DOES_ENTITY_EXIST(all[size_t(i)])) g_cars.push_back(pos(all[size_t(i)]));
}
bool freeOfCars(Vector3 p, float r) {
    for (const Vector3& c : g_cars) if (flatTo(c, p) < r && std::fabs(c.z - p.z) < 8.f) return false;
    return true;
}
// Whether an engine can stand there: dry, level, about as high as the wreck lies.
bool standable(Vector3* p, float z) {
    bool wet = false;
    const float h = ground(V(p->x, p->y, z), &wet);
    if (wet || std::fabs(h - z) > 5.f) return false;
    for (int i = 0; i < 4; ++i) {
        const float a = 1.5708f * float(i);
        bool w = false;
        if (std::fabs(ground(V(p->x + 4.f * std::cos(a), p->y + 4.f * std::sin(a), z), &w) - h) > 1.2f || w) return false;
    }
    p->z = h;
    return true;
}
// Whether one can drive from there to here in a straight line: no wall or tree in between, no water, no ditch.
bool openWay(Vector3 a, Vector3 b, int what = 1 | 256) {
    for (float up : {1.3f, 2.6f}) {
        alignas(16) uint32_t hit[4] = {}, ent[4] = {};
        alignas(16) float end[4] = {}, n[4] = {};
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(a.x, a.y, a.z + up), V(b.x, b.y, b.z + up), what, me(), 7);
        if (h && vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(n), reinterpret_cast<uint64_t>(ent), FALSE) == 2 && (hit[0] & 0xFF)) return false;
    }
    const int n = std::max(2, int(flatTo(a, b) / 14.f));
    float last = a.z;
    for (int i = 1; i < n; ++i) {
        const float k = float(i) / float(n);
        bool wet = false;
        const float z = ground(V(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, last), &wet);
        if (wet || std::fabs(z - last) > 3.f) return false;
        last = z;
    }
    return true;
}
// Aircraft that stand or lie about: neither the ways nor the game's own steering know of them, and an engine that takes the short way gets stuck under a wing.
struct Block { Vector3 at; float r, length, span, mid; Entity v; };
std::vector<Block> g_blocks;
void lookForBlocks(Vector3 a) {
    g_blocks.clear();
    for (const Craft& f : g_craft) {
        if (f.length < 14 || f.heli || !ENTITY::DOES_ENTITY_EXIST(f.v) || ENTITY::GET_ENTITY_SPEED(f.v) > 3) continue;
        const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(f.v, V(0, (f.front + f.back) / 2, 0));
        if (flatTo(q, a) < 1500 && std::fabs(q.z - a.z) < 30) g_blocks.push_back({q, 0.5f * std::max(f.length, f.span) + 5.f, f.length, f.span, (f.front + f.back) / 2, f.v});
    }
}
// Under one of them, or nearly: its hull, its wings (swept back) and its tail.
bool underCraft(Vector3 p, float more) {
    for (const Block& b : g_blocks) {
        if (flatTo(p, b.at) > b.r + more + 5) continue;
        const Vector3 o = pos(b.v), f = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(b.v, V(0, 1, 0)) - o, r = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(b.v, V(1, 0, 0)) - o, d = p - o;
        const float x = std::fabs(d.x * r.x + d.y * r.y), y = d.x * f.x + d.y * f.y - b.mid, L = b.length, S = b.span / 2;
        if (std::fabs(y) < 0.5f * L + more && x < 0.05f * L + more) return true;
        if (x < S + more && y < 0.2f * L - 0.45f * x + more && y > -0.1f * L - 0.3f * x - more) return true;
        if (x < 0.2f * L + more && y < -0.32f * L + more && y > -0.5f * L - more) return true;
    }
    return false;
}
bool freeOfCraft(Vector3 a, Vector3 b, float more) {
    const int n = std::max(1, int(flatTo(a, b) / 4.f));
    for (int i = 0; i <= n; ++i) if (underCraft(a + (b - a) * (float(i) / float(n)), more)) return false;
    return true;
}
float headingTo(Vector3 a, Vector3 b) { return std::atan2(-(b.x - a.x), b.y - a.y); }
// Over the navmesh: on the airport's open ground every other way they dawdle or go round in circles.
void overField(Truck& t, Vector3 to, float speed = 22.f) { TASK::TASK_VEHICLE_GOTO_NAVMESH(t.who[0], t.v, to, speed, kHurry, 6.f); }
void turnTo(Truck& t, int state) { t.state = decltype(t.state)(state), t.since = t.moved = now(), t.again = 0; }

// The airport's own fire station: its engines and ambulances, the ones the game parks there. They're kept while you're near, for otherwise the game takes
// them away once you're 500 m off. Only these go out, and they come back to their places.
#include "airport.inc"  // kField: where one can drive at the airport, on a grid of 32 m: x, y, height, ways to E N NE NW
constexpr float kStationX = -3135, kStationY = -580;
struct Home { float x, y, z, heading; bool care; };
constexpr Home kHomes[] = {  // where they stand, for when the game hasn't put them there because you came from elsewhere
    {-3107.84f, -591.18f, 5.58f, 5.803f, false}, {-3102.04f, -594.11f, 5.55f, 5.803f, false}, {-3144.63f, -571.52f, 5.74f, 5.803f, false}, {-3150.97f, -568.66f, 5.77f, 5.781f, false},
    {-3119.83f, -585.41f, 5.63f, 5.770f, false},
    {-3084.86f, -561.99f, 5.24f, 1.572f, true}, {-3084.86f, -567.99f, 5.24f, 1.572f, true}};
struct Parked { Entity v{}; Vector3 at{}; float heading = 0; bool care = false, made = false, out = false, temp = false; };  // temp: made near a second fire, not the station's
std::vector<Parked> g_station;
bool living(const Entity& v) { return ENTITY::DOES_ENTITY_EXIST(v) && ENTITY::GET_ENTITY_HEALTH(v) > 0; }
float fromStation(Vector3 p) { return std::hypot(p.x - kStationX, p.y - kStationY); }
bool driven(const Entity& v) { const Entity d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1); return d.a || d.b; }
void adopt();
void keepStation() {
    const float far1 = fromStation(pos(me()));
    for (size_t i = 0; i < g_station.size();) {  // broken, taken by you, or one of ours with nobody to see it: no longer the station's
        Parked& p = g_station[i];
        if (p.out) { ++i; continue; }
        const bool there = living(p.v), gone = !there || driven(p.v) || flatTo(pos(p.v), p.at) > 6.f, tidy = there && !gone && p.made && far1 > 600.f;
        if (!gone && !tidy) { ++i; continue; }
        if (tidy) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&p.v));
        else if (ENTITY::DOES_ENTITY_EXIST(p.v)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&p.v));
        g_station.erase(g_station.begin() + std::ptrdiff_t(i));
    }
    if (far1 < 420.f) adopt();
}
void adopt() {  // what stands there is the station's
    int engines = 0, cares = 0;
    for (const Parked& p : g_station) if (!p.temp) ++(p.care ? cares : engines);
    if (engines >= 5 && cares >= 2) return;
    static std::vector<Entity> all(1024);
    const int n = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
    for (int i = 0; i < n; ++i) {
        const Entity e = all[size_t(i)];
        const uint64_t m = modelOf(e);
        if (m != kEngine && m != kAmbulance) continue;
        const Vector3 p = pos(e);
        const bool care = m == kAmbulance;
        if (fromStation(p) > 75.f || (care ? cares >= 2 : engines >= 5) || !living(e) || driven(e) || ENTITY::GET_ENTITY_SPEED(e) > 0.2f) continue;
        bool known = false;
        for (const Parked& k : g_station) known |= same(k.v, e);
        if (known) continue;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
        g_station.push_back({e, p, ENTITY::GET_ENTITY_HEADING(e), care});
        ++(care ? cares : engines);
        logf("station: %s at %.0f %.0f", care ? "an ambulance" : "an engine", p.x, p.y);
    }
}
void paintLike(const Entity& v, bool care);
void fillStation(int engines) {  // you came from elsewhere: the game has nothing there now, so they're put where they always stand
    adopt();
    if (fromStation(pos(me())) < 560.f) return;
    lookForCars();
    for (const Home& h : kHomes) {
        bool taken = false;
        for (const Parked& p : g_station) taken |= p.care == h.care && std::hypot(p.at.x - h.x, p.at.y - h.y) < 5.f;
        int n = 0;
        for (const Parked& p : g_station) n += p.care == h.care && !p.temp;
        if (taken || n >= (h.care ? 2 : engines) || !freeOfCars(V(h.x, h.y, h.z), 4.f)) continue;
        Parked p{{}, V(h.x, h.y, h.z), h.heading, h.care, true};
        if (!makeVehicle(h.care ? kAmbulance : kEngine, p.at, h.heading, &p.v)) continue;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p.v, TRUE, TRUE), ENTITY::FREEZE_ENTITY_POSITION(p.v, TRUE);
        paintLike(p.v, h.care);
        g_station.push_back(p);
        logf("station: %s put at %.0f %.0f", h.care ? "an ambulance" : "an engine", h.x, h.y);
    }
}
bool man(Truck& t) {  // its crew gets in
    const Vector3 at = pos(t.v);
    for (int i = 0; i < 2; ++i) {
        const uint64_t who = !t.care ? 0x49CBEA11ECC603FCull : i ? 0x6134999300302880ull : 0x903978ED51A7B94Aull;  // s_m_x_vd_firefighteruniform_00, s_f_x_aa_emt_00, s_m_x_aa_emt_00
        if (!makePed(who, V(at.x, at.y, at.z + 1.5f), 0, &t.who[i])) { if (i) break; return false; }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(t.who[i], TRUE, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(t.who[i], TRUE);
        PED::SET_PED_KEEP_TASK(t.who[i], TRUE);
        PED::SET_PED_INTO_VEHICLE(t.who[i], t.v, i - 1);
        WAIT(120);  // not all at once: a dozen people made within half a second stopped the game (once)
    }
    PED::SET_DRIVER_ABILITY(t.who[0], 1.f);
    ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(t.v, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(t.v, TRUE, TRUE, FALSE);
    siren(t.v, TRUE);
    t.last = pos(t.v);
    return true;
}
// The ways over the airport from one place, round the wreck.
struct Ways {
    std::vector<float> d;
    std::vector<int> from;
    static int find(int x, int y) {
        const auto* e = std::lower_bound(std::begin(kField), std::end(kField), std::make_pair(x, y), [](const Field& f, const std::pair<int, int>& k) { return f.x != k.first ? f.x < k.first : f.y < k.second; });
        return e != std::end(kField) && e->x == x && e->y == y ? int(e - kField) : -1;
    }
    static Vector3 at(int i) { return V(32.f * float(kField[i].x), 32.f * float(kField[i].y), 0.1f * float(kField[i].z)); }
    static int nearest(Vector3 p) {
        int best = -1;
        float least = 60.f;
        for (int i = 0; i < int(std::size(kField)); ++i) { const float d = flatTo(at(i), p); if (d < least) least = d, best = i; }
        return best;
    }
    void look(int start) {
        static const int kTo[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
        const int n = int(std::size(kField));
        d.assign(size_t(n), 1e9f), from.assign(size_t(n), -1);
        static std::vector<unsigned char> open;  // to how many sides one can go on
        if (open.empty()) {
            open.assign(size_t(n), 0);
            for (int i = 0; i < n; ++i) for (int k = 0; k < 4; ++k) if (kField[i].ways >> k & 1) if (const int o = find(kField[i].x + kTo[k][0], kField[i].y + kTo[k][1]); o >= 0) ++open[size_t(i)], ++open[size_t(o)];
        }
        if (start < 0) return;
        std::vector<std::pair<float, int>> heap{{0.f, start}};
        d[size_t(start)] = 0;
        const auto more = std::greater<std::pair<float, int>>();
        while (!heap.empty()) {
            std::pop_heap(heap.begin(), heap.end(), more);
            const auto [l, i] = heap.back();
            heap.pop_back();
            if (l > d[size_t(i)]) continue;
            for (int k = 0; k < 8; ++k) {
                const int s = k < 4 ? 1 : -1, x = kTo[k % 4][0] * s, y = kTo[k % 4][1] * s;
                const int o = find(kField[i].x + x, kField[i].y + y);
                if (o < 0 || !(kField[s > 0 ? i : o].ways >> (k % 4) & 1) || (!g_blocks.empty() && !freeOfCraft(at(i), at(o), 6.f) && !underCraft(at(i), 6.f))) continue;
                const float w = l + (x && y ? 45.25f : 32.f) * (1.f + 0.2f * float(8 - open[size_t(o)]));  // rather over the open than close by the buildings
                if (w < d[size_t(o)]) d[size_t(o)] = w, from[size_t(o)] = i, heap.push_back({w, o}), std::push_heap(heap.begin(), heap.end(), more);
            }
        }
    }
    std::vector<Vector3> to(int i) const {
        std::vector<Vector3> out;
        for (; i >= 0 && out.size() < 400; i = from[size_t(i)]) out.push_back(at(i));
        std::reverse(out.begin(), out.end());
        return out;
    }
};
void smooth(std::vector<Vector3>& p) {  // no corners as on a chessboard
    for (int k = 0; k < 3; ++k) {
        const std::vector<Vector3> o = p;
        for (size_t i = 1; i + 1 < p.size(); ++i) if (const Vector3 q = (o[i - 1] + o[i] * 2.f + o[i + 1]) * 0.25f; g_blocks.empty() || !underCraft(q, 6.f)) p[i] = q;
    }
}
void dry(Truck& t);
void leaveBe(Truck& t) {  // broken, or taken by you: the game clears it away later
    dry(t);
    for (Entity* e : {&t.who[0], &t.who[1], &t.v}) if ((e->a || e->b) && ENTITY::DOES_ENTITY_EXIST(*e)) {
        if (e == &t.v) ENTITY::FREEZE_ENTITY_POSITION(t.v, FALSE), VEHICLE::SET_VEHICLE_HANDBRAKE(t.v, FALSE), siren(t.v, FALSE);
        ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(e));
    }
    t.state = Truck::GONE;
    g_station[t.home].v = Entity{}, g_station[t.home].out = false;
}
void parkIt(Truck& t) {  // back at its place: just as it stood
    const Parked& h = g_station[t.home];
    for (Entity& e : t.who) if ((e.a || e.b) && ENTITY::DOES_ENTITY_EXIST(e)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
    ENTITY::FREEZE_ENTITY_POSITION(t.v, FALSE);
    ENTITY::SET_ENTITY_COORDS(t.v, h.at, FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_HEADING(t.v, h.heading);
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(t.v, 0.f, FALSE), VEHICLE::SET_VEHICLE_HANDBRAKE(t.v, FALSE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(t.v, FALSE, TRUE, FALSE), siren(t.v, FALSE);
    if (fromStation(pos(me())) > 420.f) ENTITY::FREEZE_ENTITY_POSITION(t.v, TRUE);
    t.state = Truck::GONE, g_station[t.home].out = false;
    if (h.temp) { ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&t.v)), g_station[t.home].v = Entity{}; return; }
    logf("brigade: %s is back at the station", t.care ? "an ambulance" : "an engine");
}
void setOut(Truck& t, std::vector<Vector3> path, float pace) {
    t.path = std::move(path), t.along.assign(t.path.size(), 0.f), t.gone = 0, t.asked = -1, t.pace = pace, t.remote = false, t.step = now();
    for (size_t i = 1; i < t.path.size(); ++i) t.along[i] = t.along[i - 1] + flatTo(t.path[i], t.path[i - 1]);
}
Vector3 onWay(const Truck& t, float s) {
    if (s <= 0) return t.path.front();
    for (size_t i = 1; i < t.path.size(); ++i) if (t.along[i] >= s) { const float w = t.along[i] - t.along[i - 1]; return t.path[i - 1] + (t.path[i] - t.path[i - 1]) * (w > 0.01f ? (s - t.along[i - 1]) / w : 1.f); }
    return t.path.back();
}
// Along its way. Where the game drives vehicles, it does; farther from you it doesn't (from some 300 m on they hardly move, from 500 m on not at all), there it's moved along at the same speed.
// True while it has to be moved every frame.
bool goOn(Truck& t, double when) {
    const Vector3 p = pos(t.v), you = eye();
    const float whole = t.along.back(), off = std::min(len(p - you), len(p - pos(me()))), dt = float(std::min(0.25, when - t.step));
    t.step = when;
    if (!t.remote && off > 290.f) {
        t.remote = true, t.asked = -1;
        ENTITY::FREEZE_ENTITY_POSITION(t.v, TRUE);
    } else if (t.remote && off < 220.f && t.gone > 3.f) {
        t.remote = false, t.asked = -1, t.moved = when, t.last = p;
        ENTITY::FREEZE_ENTITY_POSITION(t.v, FALSE);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(t.v, TRUE, 0, FALSE);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(t.v, t.pace, FALSE);
    }
    if (t.remote) {
        t.gone = std::min(whole, t.gone + t.pace * std::min(1.f, 0.25f + t.gone / 60.f) * dt);
        const Vector3 q = onWay(t, t.gone), a = onWay(t, std::min(whole, t.gone + 7.f)), b = onWay(t, std::max(0.f, t.gone - 5.f));
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(t.v, V(q.x, q.y, q.z + t.lift), FALSE, FALSE, FALSE, -1.f);
        if (flatTo(a, b) > 1.f) ENTITY::SET_ENTITY_HEADING(t.v, headingTo(b, a));
        return true;
    }
    // how far it is: the nearest point a little ahead of the last
    float best = 1e9f, at = t.gone;
    for (float s = t.gone; s < std::min(whole, t.gone + 60.f); s += 3.f) { const float d = flatTo(onWay(t, s), p); if (d < best) best = d, at = s; }
    t.gone = at;
    if (t.asked < 0 || (t.gone > t.asked - t.ahead && t.asked < whole)) {
        float far2 = 90;  // as far as the straight way there keeps clear of aircraft: the game drives that, not the way as it was laid out
        while (far2 > 16 && !g_blocks.empty() && !freeOfCraft(p, onWay(t, std::min(whole, t.gone + far2)), 3.f)) far2 -= 12;
        t.asked = std::min(whole, t.gone + far2), t.ahead = 0.55f * far2;
        overField(t, onWay(t, t.asked), t.asked >= whole ? std::min(t.pace, 16.f) : t.pace);
    }
    return false;
}
// The engine's own water cannon, at the fire, out of its muzzle. (The game lets a driver fire it, but only level over the bonnet; this is what it draws then, aimed.)
void water(Truck& t) {
    const int muzzle = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(t.v, int(joaat("weapon_1a")));
    const Vector3 at = muzzle > 0 ? ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(t.v, muzzle) : ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(t.v, V(0, 1.23f, 2.11f)), to = t.aim - at;
    const float d = std::hypot(to.x, to.y), yaw = std::atan2(to.y, to.x), far1 = len(to);
    t.jet = fx::loop("water_cannon_jet", at, std::clamp(far1 / 10.5f, 1.2f, 3.2f), V(0, -(std::atan2(to.z, d) + 0.14f), yaw));
    t.spray = fx::loop("water_cannon_spray", t.aim, 1.f);
}
void dry(Truck& t) { fx::stop(t.jet, false), fx::stop(t.spray, false), t.jet = t.spray = 0; }

// The two of an ambulance get out and run to who lies there, each to another one; with nobody hurt they stand by in front of it.
void care(Truck& k, Vector3 at, std::vector<Entity>& helped) {
    static std::vector<Entity> all(1024);
    const int n = std::min(1024, worldGetAll(VH_WORLD_PEDS, all.data(), 1024));
    const Vector3 p = pos(k.v);
    for (int i = 0; i < 2; ++i) {
        if (!ENTITY::DOES_ENTITY_EXIST(k.who[i])) continue;
        float least = 90.f;
        for (int j = 0; j < n; ++j) {
            const Entity& e = all[size_t(j)];
            if (same(e, me()) || !ENTITY::DOES_ENTITY_EXIST(e) || !(PED::IS_PED_DEAD_OR_DYING(e, TRUE) & 0xFF) || (PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE) & 0xFF)) continue;
            bool taken = false;
            for (const Entity& h : helped) taken |= same(h, e);
            const float d = flatTo(pos(e), p);
            if (!taken && d < least && std::fabs(pos(e).z - p.z) < 4.f) least = d, k.hurt[i] = e;
        }
        Vector3 to = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(k.v, V(i ? 2.6f : -2.6f, 7.f, 0));
        if (k.hurt[i].a || k.hurt[i].b) helped.push_back(k.hurt[i]), to = pos(k.hurt[i]);
        TASK::TASK_GO_TO_COORD_ANY_MEANS(k.who[i], to, 2.6f, Entity{}, FALSE, 0, -1.f);
    }
}
Vector3 inCraftOf(const Entity& v, Vector3 at) {
    const Vector3 o = pos(v), d = at - o, f = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, 1, 0)) - o, r = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(1, 0, 0)) - o;
    return V(d.x * r.x + d.y * r.y + d.z * r.z, d.x * f.x + d.y * f.y + d.z * f.z, 0);
}
// How high the ground is that it lies on: the middle one of seven looks, as the one right under it finds something else now and then.
float groundAbout(Vector3 at, const Entity& wreck, float r) {
    float h[7];
    for (int i = 0; i < 7; ++i) h[i] = ground(i ? V(at.x + r * std::cos(1.0472f * float(i)), at.y + r * std::sin(1.0472f * float(i)), at.z) : at, nullptr, wreck);
    std::sort(h, h + 7);
#ifdef LAB
    logf("ground about: %.1f %.1f %.1f %.1f %.1f %.1f %.1f", h[0], h[1], h[2], h[3], h[4], h[5], h[6]);
#endif
    return h[3];
}
bool seated(const Truck& k) { return same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(k.v, -1), k.who[0]); }
void release(Truck& k) {  // it can drive again
    if (k.jet) dry(k);
    ENTITY::FREEZE_ENTITY_POSITION(k.v, FALSE), VEHICLE::SET_VEHICLE_HANDBRAKE(k.v, FALSE);
    TASK::CLEAR_PED_TASKS(k.who[0], TRUE, FALSE);
}
void goHome(Truck& k) {
    const Vector3 p = pos(k.v), here = V(p.x, p.y, p.z - k.lift), h = g_station[k.home].at;
    siren(k.v, FALSE), release(k);
    std::vector<Vector3> path = k.path;  // the way it came
    if (k.state == Truck::ROAD) while (path.size() > 3 && k.along[path.size() - 1] > k.gone + 20.f) path.pop_back();
    std::reverse(path.begin(), path.end());
    if (k.fromField || g_station[k.home].temp) {  // it came from another fire: from here straight home
        Ways w;
        lookForBlocks(p), w.look(Ways::nearest(p));
        if (std::vector<Vector3> q = w.to(Ways::nearest(V(-3104, -560, 4.4f))); q.size() > 1) path = q, smooth(path), path.push_back(V(h.x, h.y, h.z - k.lift));
    }
    path.insert(path.begin(), here);
    setOut(k, path, 18.f), turnTo(k, Truck::AWAY), k.tried = 0, k.fromField = false;
}
struct Plan {
    std::vector<Spot> spots;
    size_t engines = 0;
    Ways ways;
    Vector3 at{}, lowAim{};
    float length = 0;
    bool low = false, calm = false;
};
// Where the water goes from there: at the roof's openings, those ahead of the wings at the front one, and one of them at the cockpit; while only an engine burns, there. Asked again and again,
// as the wreck may still move, and its openings come later.
Vector3 fireFrom(const Entity& wreck, const Crash& c, Vector3 from, bool nose) {
    const float y = inCraftOf(wreck, from).y, mid = (c.front + c.back) / 2;
    const wreck::Shape* w = wreck::shapeOf(wreck);
    wreck::P pane;
    Vector3 aim = V(0, mid + (y > mid ? 0.2f : -0.02f) * c.length, 0.045f * c.length);
    if (c.low && c.roofAt == 0) return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(wreck, c.aim);
    if (nose && wreck::cockpitOf(wreck, &pane)) {
        aim = V(pane.x, pane.y, pane.z);
        if (w) wreck::moved(wreck, &aim);
    } else if (w && !w->open.empty()) {
        const wreck::Opening* best = &w->open[0];
        for (const wreck::Opening& o : w->open) if ((y > mid) == (o.y > best->y)) best = &o;
        aim = V(0, best->y, w->zc + 0.9f * w->r);
        wreck::moved(wreck, &aim);
    }
    return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(wreck, aim);
}
// Where they would stand at this wreck; false when nobody comes.
bool plan(const Entity& wreck, Plan& to) {
    Crash* c = crashOf(wreck);
    if (!c || !ENTITY::DOES_ENTITY_EXIST(wreck)) return false;
    double longest = 0;
    for (const Loop& l : c->loops) longest = std::max(longest, l.until);
    if (longest < now() + 60) { logf("brigade: it has burnt out by itself"); return false; }  // or nearly
    const bool low = to.low = c->low;
    to.calm = c->calm;
    const float length = c->length, span = c->span, front = c->front, back = c->back;
    to.length = length;
    // One that came down fast slides on for a hundred metres and more: they'd stand, and spray, where it was. So first it has to lie still.
    {
        const double from = now();
        Vector3 was = pos(wreck);
        for (double calm = from; now() - from < 25 && now() - calm < 1.2;) {
            WAIT(200);
            if (!ENTITY::DOES_ENTITY_EXIST(wreck)) return false;
            if (len(pos(wreck) - was) > 0.4f) was = pos(wreck), calm = now();
        }
        if (now() - from > 2) logf("brigade: it lies still now, %.0f s after the call", now() - from);
        if (!(c = crashOf(wreck))) return false;
    }
    const Vector3 at = to.at = pos(wreck);
    // Farther from you than some 300 m the game has no ground one could feel. The airport was surveyed: its places near there are what's known then.
    const float known = c->ground;
    bool blind = false;
    const auto look = [&] {
        const float g = groundAbout(at, wreck, 0.3f * length);
        blind = g < at.z - 100.f;
        const int n = Ways::nearest(at);
        return !blind ? g : known > -1000.f ? known : n >= 0 ? Ways::at(n).z : g;
    };
    float z = look();
    // Where they would stand, nose to the wreck: two on either side, before and behind the wings, and some to choose from where one of these is no good; the ambulances farther off.
    std::vector<Spot>& spots = to.spots;
    Ways& ways = to.ways;
    lookForBlocks(at), ways.look(Ways::nearest(V(-3104, -560, 4.4f)));
    if (Ways::nearest(at) < 0) { logf("brigade: too far from the airport's fire station: nobody comes"); return false; }
    const float side = std::clamp(0.2f * span + 11.f, 15.f, 25.f), mid = (front + back) / 2;
    int badGround = 0, noWay = 0;
    const auto place = [&](float x, float y, bool care) {
        Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(wreck, V(x, y, 0));
        if (underCraft(p, 5.f)) { ++badGround; return; }
        if (blind) {  // on or beside the ways that were driven
            const int n = Ways::nearest(p);
            if (n < 0 || flatTo(Ways::at(n), p) > 26.f || std::fabs(Ways::at(n).z - z) > 3.f) { ++badGround; return; }
            p.z = Ways::at(n).z;
        } else if (!standable(&p, z)) { ++badGround; return; }
        for (const Spot& o : spots) if (flatTo(o.at, p) < (care || o.care ? 9.f : 11.f)) return;
        const Vector3 aim = fireFrom(wreck, *c, p, false);
        // over the airport to somewhere behind that place, on the side turned away from the wreck
        Spot s{p, aim, -1, care};
        float least = 1e8f;
        for (int i = 0; i < int(std::size(kField)); ++i) {
            const Vector3 q = Ways::at(i);
            const float d = flatTo(q, p);
            if (d > 90.f || d < 12.f || ways.d[size_t(i)] > 1e8f || std::fabs(q.z - z) > 5.f) continue;
            const float off = std::fabs(std::remainder(std::atan2(q.y - p.y, q.x - p.x) - std::atan2(p.y - aim.y, p.x - aim.x), 6.2832f));
            const float cost = ways.d[size_t(i)] + 2.f * d + 40.f * off;
            if (off < 1.4f && cost < least && freeOfCraft(q, p, 3.5f) && (blind || openWay(q, p))) least = cost, s.node = i;
        }
        if (s.node >= 0) spots.push_back(s); else ++noWay;
    };
    const size_t want = length < 25.f ? 3 : 5;
    static const float kAlong[] = {0.36f, -0.42f, 0.5f, -0.55f, 0.28f, -0.34f};
    for (int tries = 0; tries < 6 && spots.size() < 2; ++tries) {  // right after you came there the ground may not be there yet
        if (tries) spots.clear(), WAIT(3000), z = look();
        for (float more : {0.f, 9.f}) for (float y : kAlong) for (float s : {1.f, -1.f}) if (spots.size() < want && ENTITY::DOES_ENTITY_EXIST(wreck)) place(s * (side + more), mid + y * length, false);
        for (float y : {0.5f * length + 24.f, -0.5f * length - 24.f}) if (spots.size() < want && ENTITY::DOES_ENTITY_EXIST(wreck)) place(0, mid + y, false);
        if (!ENTITY::DOES_ENTITY_EXIST(wreck)) return false;
    }
    if (spots.size() < 2) { logf("brigade: no open way to the wreck (%zu places): nobody comes; %d on bad ground, %d without a way; the ground there %.1f, right under it %.1f", spots.size(), badGround, noWay, z, ground(at, nullptr, wreck)); return false; }
    const size_t engines = to.engines = spots.size();
    for (float y : {0.22f, -0.3f, 0.45f, -0.5f, 0.05f}) for (float s : {1.f, -1.f}) if (spots.size() < engines + (length < 25.f ? 1 : 2) && ENTITY::DOES_ENTITY_EXIST(wreck)) place(s * (side + 17.f), mid + y * length, true);
    logf("brigade: places for %zu engines and %zu ambulances%s", engines, spots.size() - engines, blind ? ", you're too far off to look closely" : "");
    return true;
}
// The fire brigade at one fire, up to when they're all home, or it's out and there's another one: then those still out go straight on to that.
int g_crews = 0;                // how many are out
std::vector<Entity> g_served;   // the wrecks they're at
void answer(const Entity wreck, std::vector<Truck>& all, bool close) {  // close: the station's are out at another fire, so these come from near by, out of your sight
    all.erase(std::remove_if(all.begin(), all.end(), [](const Truck& k) { return k.state == Truck::GONE; }), all.end());
    Plan job;
    const bool going = plan(wreck, job);
    if (!going && all.empty()) return;
    const Vector3 at = job.at;
    const float length = job.length;
    const bool low = job.low, calm = job.calm;
    const double t0 = now();
    std::vector<Entity> helped;
    double first = 0, out = going ? 0 : t0 - 10;
    double aimed = 0;
    Crash* c = nullptr;
    if (going) {
        for (Truck& k : all) {  // those still out: each to the place it is nearest to, the rest drive home
            if (!living(k.v) || !living(k.who[0])) continue;
            const Vector3 p = pos(k.v);
            Spot* best = nullptr;
            for (Spot& q : job.spots) if (q.node >= 0 && q.care == k.care && (!best || flatTo(q.at, p) < flatTo(best->at, p))) best = &q;
            if (!best) { if (k.state != Truck::AWAY) goHome(k); continue; }
            Ways w;
            w.look(Ways::nearest(p));
            std::vector<Vector3> path = w.to(best->node);
            if (path.size() < 2 && flatTo(Ways::at(best->node), p) > 60.f) { if (k.state != Truck::AWAY) goHome(k); continue; }
            release(k);
            smooth(path);
            path.insert(path.begin(), V(p.x, p.y, p.z - k.lift));
            path.push_back(best->at + (best->at - best->aim) * (18.f / std::max(8.f, len(best->at - best->aim)))), path.back().z = best->at.z;
            k.spot = best->at, k.aim = best->aim, best->node = -1;
            const bool afoot = !seated(k);
            setOut(k, path, 28.f), turnTo(k, Truck::ROAD);
            if (afoot) k.since = t0 + 14;  // its crew gets in first
            for (int i = 0; i < 2; ++i) if (afoot && ENTITY::DOES_ENTITY_EXIST(k.who[i])) TASK::TASK_ENTER_VEHICLE(k.who[i], k.v, 13000, i - 1, 2.f, 1);
            k.hurt[0] = k.hurt[1] = Entity{}, k.walked = k.back = false, k.tried = 0, k.fromField = true;
            siren(k.v, TRUE);
            logf("brigade: %s goes on to the next fire, %.0f m", k.care ? "an ambulance" : "an engine", k.along.back());
        }
        bool near2 = false;
        // Those the station has: not more than are needed, not more than are there.
        if (!close) {
            fillStation(int(job.engines));
            size_t there = 0;
            for (const Parked& p : g_station) there += !p.out && !p.care && living(p.v);
            if (!there) near2 = true, logf("brigade: the station has none just now: they come from near by");  // far from you the game hasn't got it
        }
        std::vector<Vector3> made;
        double start = t0;
        for (const Spot& q : job.spots) {
            if (q.node < 0) continue;  // taken
            if (close || near2) {
                std::vector<Vector3> path = job.ways.to(q.node);
                smooth(path);
                if (path.empty()) continue;
                float back2 = flatTo(path.back(), q.at);
                size_t i = path.size() - 1, best = i;
                lookForCars();
                for (; i > 0; --i) {  // back along the way it would have come, to where you don't see it appear
                    back2 += flatTo(path[i], path[i - 1]);
                    const Vector3 h = path[i - 1];
                    bool free2 = freeOfCars(V(h.x, h.y, h.z + 1), 6.f) && len(h - pos(me())) > 45.f;
                    for (const Vector3& o : made) free2 &= flatTo(o, h) > 15.f;
                    if (back2 < 90 || !free2) continue;
                    best = i - 1;
                    if (!inSight(V(h.x, h.y, h.z + 1.5f)) || back2 > 420) break;
                }
                if (best + 1 >= path.size()) continue;
                path.erase(path.begin(), path.begin() + std::ptrdiff_t(best));
                Truck n;
                Parked b{{}, V(path[0].x, path[0].y, path[0].z + n.lift), headingTo(path[0], path[1]), q.care, true, true, true};
                made.push_back(path[0]);
                if (!makeVehicle(q.care ? kAmbulance : kEngine, b.at, b.heading, &b.v)) continue;
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(b.v, TRUE, TRUE), paintLike(b.v, q.care);
                n.v = b.v, n.care = q.care, n.spot = q.at, n.aim = q.aim;
                if (!man(n)) { for (Entity& e : n.who) if ((e.a || e.b) && ENTITY::DOES_ENTITY_EXIST(e)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e)); ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b.v)); continue; }
                n.home = g_station.size(), g_station.push_back(b);
                path.push_back(q.at + (q.at - q.aim) * (18.f / std::max(8.f, len(q.at - q.aim)))), path.back().z = q.at.z;
                setOut(n, path, 24.f), n.since = now(), n.state = Truck::ROAD;
                logf("brigade: %s from near by, %.0f m to go, from %.0f %.0f", n.care ? "an ambulance" : "an engine", n.along.back(), b.at.x, b.at.y);
                all.push_back(n);
                continue;
            }
            size_t h = 0;
            while (h < g_station.size() && (g_station[h].out || g_station[h].care != q.care || !living(g_station[h].v))) ++h;
            if (h == g_station.size()) continue;
            Truck n;
            n.home = h, n.v = g_station[h].v, n.care = q.care, n.spot = q.at, n.aim = q.aim;
            if (!man(n)) { logf("brigade: the game makes no crew"); for (Entity& e : n.who) if ((e.a || e.b) && ENTITY::DOES_ENTITY_EXIST(e)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e)); continue; }
            g_station[h].out = true;
            const float a = g_station[h].heading;
            const Vector3 p = g_station[h].at;
            std::vector<Vector3> path = job.ways.to(q.node);
            path.insert(path.begin(), {V(p.x, p.y, p.z - n.lift), V(p.x - 14.f * std::sin(a), p.y + 14.f * std::cos(a), p.z - n.lift)});
            smooth(path);
            path.push_back(q.at + (q.at - q.aim) * (18.f / std::max(8.f, len(q.at - q.aim)))), path.back().z = q.at.z;
            setOut(n, path, 28.f);
            n.since = start, start += 1.4;  // one after the other
            n.state = Truck::ROAD;
            logf("brigade: %s %zu, %.0f m to go, sets out from %.0f %.0f", n.care ? "ambulance" : "engine", all.size() + 1, n.along.back(), p.x, p.y);
            all.push_back(n);
        }
        if (all.empty()) { logf("brigade: the station has none: nobody comes"); return; }
    }
    for (;;) {
        const double t = now();
        c = crashOf(wreck);
        if (out == 0 && (!ENTITY::DOES_ENTITY_EXIST(wreck) || !g_set.on || (first == 0 && t - t0 > 240))) out = t, logf("brigade: called off");
        bool busy = false, quick = false;
        for (Truck& k : all) {
            if (k.state == Truck::GONE) continue;
            if (!living(k.v) || !living(k.who[0]) || same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(k.v, -1), me())) { leaveBe(k); continue; }
            busy = true;
            const Vector3 p = pos(k.v);
#ifdef LAB
            static double say = 0;
            if (&k == &all.front() && t > say + 4) {
                say = t;
                std::string l;
                for (const Truck& q : all) { char h[120]; const Vector3 e = pos(q.v); snprintf(h, sizeof h, " | v%d %d%s at %.0f %.0f, %.0f of %.0f, %.0f m/s, %.0f m left, still %.0f s", int(q.home), int(q.state), q.remote ? " far" : "", e.x, e.y, q.gone, q.along.back(), ENTITY::GET_ENTITY_SPEED(q.v), flatTo(e, q.spot), t - q.moved); l += h; }
                logf("engines:%s", l.c_str());
            }
#endif
            if (flatTo(p, k.last) > 2.5f) k.last = p, k.moved = t;
            const double still = t - k.moved;
#ifdef LAB
            if (g_flip && !k.care && !k.remote && (k.state == Truck::ROAD || k.state == Truck::AWAY)) g_flip = false, ENTITY::SET_ENTITY_COORDS(k.v, V(p.x, p.y, p.z + 3.f), FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_ROTATION(k.v, V(0, 3.1f, 0), 2, TRUE), logf("brigade: flipped one, upright %.2f", ENTITY::GET_ENTITY_UPRIGHT_VALUE(k.v));
#endif
            // One that rolled over would never get anywhere, and the others would never be done: back on its wheels, unseen if that's soon.
            if (k.state != Truck::THERE && !k.remote && ENTITY::GET_ENTITY_UPRIGHT_VALUE(k.v) < 0.4f && ENTITY::GET_ENTITY_SPEED(k.v) < 1.f) {
                if (k.over == 0) k.over = t;
                if (t - k.over > (inSight(p) ? 12 : 4)) {
                    ENTITY::SET_ENTITY_COORDS(k.v, V(p.x, p.y, p.z + 1.f), FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_HEADING(k.v, ENTITY::GET_ENTITY_HEADING(k.v));
                    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(k.v, TRUE, 0, FALSE);
                    k.over = 0, k.moved = t, k.asked = -1, k.tried = t;
                    logf("brigade: one had rolled over, upright again (%.2f)", ENTITY::GET_ENTITY_UPRIGHT_VALUE(k.v));
                }
                continue;
            }
            k.over = 0;
            if (k.state == Truck::ROAD || k.state == Truck::AWAY) {
                if (t < k.since) { k.moved = k.step = t; continue; }
                if (!seated(k)) { PED::SET_PED_INTO_VEHICLE(k.who[0], k.v, -1); if (ENTITY::DOES_ENTITY_EXIST(k.who[1])) PED::SET_PED_INTO_VEHICLE(k.who[1], k.v, 0); k.asked = -1; }
                const float whole = k.along.back();
                if (k.tried < t) {
                    bool close = false;  // one of them right ahead: slower
                    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(k.v);
                    for (const Truck& o : all) if (&o != &k && o.state != Truck::GONE && t > o.since) { const Vector3 d = pos(o.v) - p; const float ahead = d.x * f.x + d.y * f.y; close |= ahead > 0 && ahead < 26.f && std::fabs(d.x * f.y - d.y * f.x) < 4.f; }
                    if (close != k.slow && !k.remote) k.slow = close, TASK::SET_DRIVE_TASK_CRUISE_SPEED(k.who[0], close ? 7.f : k.pace);
                    quick |= goOn(k, t);
                }
                if (k.state == Truck::AWAY && g_station[k.home].temp && t - k.since > 6 && !inSight(p) && len(p - pos(me())) > 50.f) { parkIt(k); continue; }
                if (k.state == Truck::ROAD && (whole - k.gone < 12.f || flatTo(p, k.spot) < 20.f)) {
                    if (!k.remote) turnTo(k, Truck::FIELD), overField(k, k.spot, 11.f);
                    else if (whole - k.gone < 1.f) {  // you're too far off for the game to drive it: it stands there then
                        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(k.v, V(k.spot.x, k.spot.y, k.spot.z + k.lift), FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_HEADING(k.v, headingTo(k.spot, k.aim));
                        turnTo(k, Truck::THERE);
                    }
                } else if (k.state == Truck::AWAY && (whole - k.gone < 3.f || flatTo(p, g_station[k.home].at) < 5.f || (whole - k.gone < 40.f && still > 6))) {
                    if (k.remote || !inSight(p) || flatTo(p, g_station[k.home].at) < 8.f || still > 12) parkIt(k);
                } else if (!k.remote && still > 4 && k.tried < t) {  // something is in the way: back a little, and on past it
                    ++k.again, k.moved = t, k.asked = -1;
                    if (k.again == 3) for (const Block& b : g_blocks) if (flatTo(b.at, p) < b.r + 12 && ENTITY::DOES_ENTITY_EXIST(b.v)) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(k.v, b.v, FALSE);  // it got stuck there all the same: let it through
                    if (k.again % 4 == 0 && !inSight(p)) {
                        k.gone = std::min(whole, k.gone + 30.f);
                        const Vector3 q = onWay(k, k.gone);
                        ENTITY::SET_ENTITY_COORDS(k.v, V(q.x, q.y, q.z + 1.5f), FALSE, FALSE, FALSE, FALSE, -1.f);
                        logf("brigade: one was stuck, goes on from %.0f %.0f", q.x, q.y);
                    } else TASK::TASK_VEHICLE_TEMP_ACTION(k.who[0], k.v, k.again % 2 ? 13 : 14, 1700), k.tried = t + 1.7;  // backwards, to one side or the other
                }
            } else if (k.state == Truck::FIELD) {
                const float left = flatTo(p, k.spot);
                if (left < 5.f || (still > 3 && left < 30.f) || (still > 8 && left < 60.f)) {
                    TASK::TASK_VEHICLE_TEMP_ACTION(k.who[0], k.v, 27, 200000);
                    VEHICLE::SET_VEHICLE_HANDBRAKE(k.v, TRUE);
                    turnTo(k, Truck::THERE);
                } else if (still > 1.5 && t - k.tried > 2) k.tried = t, overField(k, k.spot, 9.f);
            } else if (k.state == Truck::THERE && k.care) {
                if (!k.walked && k.remote) {  // nobody gets out where the game has no ground yet
                    if (len(p - pos(me())) < 200.f) k.remote = false, ENTITY::FREEZE_ENTITY_POSITION(k.v, FALSE), VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(k.v, TRUE, 0, FALSE);
                } else if (!k.walked && ENTITY::GET_ENTITY_SPEED(k.v) < 0.5f) {
                    k.walked = true, k.tried = t;
                    for (const Entity& w : k.who) if (ENTITY::DOES_ENTITY_EXIST(w)) TASK::TASK_LEAVE_VEHICLE(w, k.v, 0, Entity{}, 0, 0);
                    logf("brigade: an ambulance is there, %.0f s after the call", t - t0);
                } else if (k.walked && !k.back && k.tried > 0 && t - k.tried > 2.5) {
                    k.tried = 0, care(k, at, helped);
                    logf("brigade: its crew goes to %d who lie there", int((k.hurt[0].a || k.hurt[0].b) + (k.hurt[1].a || k.hurt[1].b)));
                }
            } else if (k.state == Truck::THERE) {
                const float off = std::remainder(headingTo(p, k.aim) - headingTo(V(0, 0, 0), ENTITY::GET_ENTITY_FORWARD_VECTOR(k.v)), 6.2832f);
                if (!k.jet && out == 0 && t - k.since < 4 && std::fabs(off) > 0.12f && std::fabs(off) < 1.7f) {  // the last of its turn, as it comes to a stop
                    ENTITY::SET_ENTITY_HEADING(k.v, headingTo(V(0, 0, 0), ENTITY::GET_ENTITY_FORWARD_VECTOR(k.v)) + std::clamp(off, -0.045f, 0.045f));
                    quick = true;
                } else if (!k.jet && out == 0 && (ENTITY::GET_ENTITY_SPEED(k.v) < 0.6f || t - k.since > 5)) {
                    ENTITY::FREEZE_ENTITY_POSITION(k.v, TRUE);  // the jet stands where it's put: so must the engine
                    water(k);
                    if (first == 0) first = t;
                    logf("brigade: water, %.0f m from the hull's middle, %.0f s after the call, %.0f degrees off its nose", flatTo(p, at), t - t0, off * 57.3f);
                    if (first == t)  // from the first water on it's out in two minutes, one fire after the other; what else burns there too
                        for (Crash& o : g_crashes) {
                            if (flatTo(o.at, at) > 0.5f * (length + o.length) + 40.f) continue;
                            const size_t n = o.loops.size();
                            std::stable_partition(o.loops.begin(), o.loops.end(), [](const Loop& l) { return !l.big; });  // the big ones last
                            for (size_t i = 0; i < n; ++i) o.loops[i].until = std::min(o.loops[i].until, t + 30 + (kOutIn - 30) * double(i + 1) / double(n));
                        }
                }
            }
        }
        if (first > 0 && out == 0 && c && t > aimed + 0.6 && ENTITY::DOES_ENTITY_EXIST(wreck)) {
            aimed = t;
            if (flatTo(pos(wreck), at) > 15.f) {  // it has been pushed on: they come after it
                logf("brigade: the wreck has moved %.0f m, they go after it", flatTo(pos(wreck), at));
                for (Truck& k : all) if (k.jet) dry(k);
                g_calls.insert(g_calls.begin(), wreck);
                break;
            }
            const Truck* ahead = nullptr;
            int front2 = 0;
            float most = 0;
            for (const Truck& k : all) if (!k.care && k.state == Truck::THERE) if (const float y = inCraftOf(wreck, k.spot).y; y > (c->front + c->back) / 2) if (++front2; !ahead || y > most) most = y, ahead = &k;
            for (Truck& k : all) if (!k.care && k.state == Truck::THERE) {
                const Vector3 aim = fireFrom(wreck, *c, k.spot, &k == ahead && (front2 > 1 || c->length < 25));
                if (len(aim - k.aim) < 1.f) continue;
#ifdef LAB
                logf("brigade: the water goes %.0f m on, to %.1f %.1f %.1f", len(aim - k.aim), aim.x, aim.y, aim.z);
#endif
                k.aim = aim;
                if (k.jet) dry(k), water(k);
            }
        }
        double until = first + kOutIn;
        if (calm && first > 0 && out == 0 && c) {  // is only out when the roof is
            until = std::max(until, (c->roofAt > 0 ? c->roofAt : t) + 80);
            for (Loop& l : c->loops) if (l.until > until) l.until = until - rnd(0.f, 25.f);
        }
        // Whatever burns there by now goes out by then as well, also what caught fire after the first water; and they stay until nothing does.
        int burns = 0;
        if (first > 0 && out == 0) for (Crash& o : g_crashes) {
            if (flatTo(o.at, at) > 0.5f * (length + o.length) + 40.f) continue;
            for (Loop& l : o.loops) {
                if (l.until > until) l.until = std::max(t, until - rnd(0.f, 25.f));
                if (l.until > t) ++burns;
            }
        }
        if (first > 0 && out == 0 && t > until && burns == 0) {
            out = t;
            FIRE::STOP_FIRE_IN_RANGE(at, 0.6f * length + 40.f);
            for (Crash& o : g_crashes) if (flatTo(o.at, at) < 0.5f * (length + o.length) + 40.f && t - o.t0 > 40) o.putOut = true;
            logf("brigade: the fire is out, %.0f s after the first water", t - first);
        }
        if (out > 0 && t - out > 3)
            for (Truck& k : all) if (k.state == Truck::THERE || k.state == Truck::FIELD || k.state == Truck::ROAD) {
                if (k.jet) dry(k);
                const double wait = 12 + 2.5 * double(&k - all.data());  // they roll up their things, and leave one after the other
                if (k.walked && !k.back) {
                    k.back = true;
                    for (int i = 0; i < 2; ++i) if (ENTITY::DOES_ENTITY_EXIST(k.who[i])) TASK::TASK_ENTER_VEHICLE(k.who[i], k.v, 20000, i - 1, 2.f, 1);
                }
                if (t - out < wait) continue;
                if (k.walked && !same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(k.v, -1), k.who[0])) {
                    if (t - out < wait + 18) continue;
                    PED::SET_PED_INTO_VEHICLE(k.who[0], k.v, -1);
                }
                goHome(k);
            }
        if (!busy) { logf("brigade: gone"); all.clear(); break; }
        if (out > 0 && t - out > 8 && !g_calls.empty()) break;  // the next one
        WAIT(quick ? 0 : 100);
    }
}
bool onField(Vector3 at) { return Ways::nearest(at) >= 0; }
bool brigadeComes(Vector3 at) { return g_set.brigade && fromStation(at) > 90.f && Ways::nearest(at) >= 0; }
// One crew: the station's; and a second one, from near by, for what blows up while those are out.
void crew(bool close) {
    double look = 0;
    std::vector<Truck> all;
    for (;;) {
        if (!close && g_crews == 0 && now() > look && g_set.on && g_set.brigade) look = now() + 2, keepStation();
        if (!g_calls.empty() && (!close || g_crews > 0)) {
            const Entity w = g_calls.front();
            g_calls.erase(g_calls.begin());
            bool there = false;
            for (const Entity& e : g_served) there |= same(e, w);
            if (!there) {
                ++g_crews, g_served.push_back(w);
                answer(w, all, close);
                g_served.erase(std::remove_if(g_served.begin(), g_served.end(), [&](const Entity& e) { return same(e, w); }), g_served.end()), --g_crews;
            }
        }
        WAIT(close ? 400 : 250);
    }
}
void brigade() { crew(false); }
void brigadeNear() { crew(true); }
