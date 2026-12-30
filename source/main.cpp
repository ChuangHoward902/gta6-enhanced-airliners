// Enhanced Airliners (EnhancedAirliners.asi; the test build is still called PlaneCrash): aircraft crashes that look like real ones, for GTA VI with ViceHook.
// An aircraft that hits the ground hard, or is blown up, gets: a flash, a ball of burning fuel that runs on along its
// path, a cloud of fire that rises, dust, later explosions, burning pieces, a tall column of black smoke for minutes and
// then embers. All effects are the game's own ("core"), at the size of the aircraft. LAB builds take commands from
// mods\PlaneCrash.run.
#include <random>
#include <map>
#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <deque>
#include "main.h"
#include "natives.h"

// The mod is called Enhanced Airliners; the test build keeps the working name in its files.
#ifdef LAB
#define MOD_FILE "PlaneCrash"
#else
#define MOD_FILE "EnhancedAirliners"
#endif
HMODULE g_module;
std::string g_dir;
void logf(const char* f, ...) {
    char b[600];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    static bool first = true;
    std::ofstream o(g_dir + MOD_FILE ".log", first ? std::ios::trunc : std::ios::app);
    first = false;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char h[32];
    snprintf(h, sizeof h, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    o << h << b << "\n";
}
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
double now() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(f.QuadPart);
}
Vector3 V(float x, float y, float z) { Vector3 v; v.x = x, v.y = y, v.z = z; return v; }
Entity me() { return PLAYER::PLAYER_PED_ID(); }

int g_cut = 0;  // lab: 1 parts, 2 tanks going later, 4 the rising cloud, 8 fires of the roof, 16 fires on the ground, 32 the first balls
namespace fx {
constexpr uint32_t kCore = 0xC27BFEA1u;
bool left(const char* n) {  // lab: 64 dirt, 128 petrol pump, 256 columns, 512 boat, 1024 car, 2048 helicopter
    const char* const w[] = {"rpg_dirt", "petrol_pump", "refinery_stack", "veh_boat", "veh_car", "veh_heli"};
    if (g_cut & 4096) return true;  // all
    for (int i = 0; i < 6; ++i) if ((g_cut & (64 << i)) && strstr(n, w[i])) return true;
    return false;
}
bool ready() {
    if (STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(kCore)) return true;
    STREAMING::REQUEST_NAMED_PTFX_ASSET(kCore);
    return false;
}
int loop(const char* n, Vector3 at, float s, Vector3 rot = {}) {
    if (!ready() || left(n)) return 0;
    GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore));
    return vh::invoke<int>(0x98DF1D7AC33CD18Cull, int(joaat(n)), at, rot, s, FALSE, FALSE, FALSE, FALSE, 0);
}
void once(const char* n, Vector3 at, float s, Vector3 rot = {}) {
    if (!ready() || left(n)) return;
    GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore));
    vh::invoke<int>(0xAEF262DAD70A4BA1ull, int(joaat(n)), at, rot, s, FALSE, FALSE, FALSE, FALSE, 0);
}
bool (*g_full)() = nullptr;  // the game has room for 128 such at once (measured), any more just don't show: this puts one out to make room
int on(const char* n, const Entity& e, Vector3 off, float s, Vector3 rot = {}) {
    if (!ready() || left(n)) return 0;
    GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore));
    const auto light = [&] { GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore)); return vh::invoke<int>(0x5841BD5608DDAE5Full, int(joaat(n)), e, off, rot, s, FALSE, FALSE, FALSE, FALSE, 0); };
    int h = light();
    for (int i = 0; h <= 0 && i < 3 && g_full && g_full(); ++i) h = light();
    return h;
}
void stop(int h, bool now) {
    if (h <= 0) return;
    GRAPHICS::STOP_PARTICLE_FX_LOOPED(h, FALSE);
    if (now) GRAPHICS::REMOVE_PARTICLE_FX(h, FALSE);
}
}  // namespace fx

// ---- Settings (PlaneCrash.ini) ----
float g_blast = 0.25f;  // how large the fireballs are
bool g_reseat = false;  // another number of passengers: they get in anew
struct Settings { int passengers = 0; float delay = 20; bool brigade = true; bool joints = true; bool dented = true, broken = false, crater = true; bool on = true; float size = 1.f, burnMinutes = 5.f, impactKmh = 45.f; bool damage = true, shake = true, helis = true; } g_set;
namespace wreck { extern bool g_flat; }
void loadSettings() {
    const std::string f = g_dir + MOD_FILE ".ini";
    if (GetFileAttributesA(f.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::ofstream o(f);
        o << "[" MOD_FILE "]\n; 1 = on, 0 = off / 開關\nEnabled=1\n; size of fire and smoke, 0.5 to 2 / 火焰與濃煙大小\nSize=1.0\n"
             "; how long the wreck burns, in minutes / 殘骸燃燒幾分鐘\nBurnMinutes=5\n; it blows up when it comes down on the ground faster than this, km/h (into a wall: twice as much lost at once) / 下墜撞地超過這個時速就爆炸（撞牆是兩倍）\nImpactKmh=45\n"
             "; the blast hurts people and cars around / 爆炸會波及周圍\nDamage=1\n; the camera shakes / 鏡頭震動\nShake=1\n; two openings are burnt in the roof, one can jump in / 機頂燒出兩個能跳進去的洞\nDents=1\n; its hull and wings are bent and dented as well / 機身和機翼也要凹折\nBent=0\n; a rocket takes off only what it hits, at its joint; only one into the middle of the hull blows the aircraft up / 火箭打哪裡就從關節掉哪裡，打中間機身才爆炸\nJoints=1\n; how large the fireballs are (0.05 to 1.5) / 爆炸火球大小\nBlast=0.25\n; it breaks in pieces (the cabin inside is gone then) / 斷成幾截（內裝會消失）\nBreakApart=0\n; a crater in the ground where it comes down, one can walk into it / 地面炸出能走進去的坑\nCrater=1\n; where the fire brigade can't come, an airliner on the ground that burns blows up so many seconds after both openings are there / 消防車到不了的地方，地面客機兩個洞都起火後幾秒爆炸\nBlowAfter=20\n; at the airport its own fire station sends five engines and its ambulances, which drive there, put the fire out in about two minutes and drive back / 機場範圍內由機場消防局派出 5 台消防車和救護車，自己開過去，約兩分鐘滅火後開回去\nBrigade=1\n; people sitting in the cabin of a 747 near you (0 to 100), gone while you fly it yourself / 你附近的 747 客艙坐幾個人，你坐進駕駛座時會先消失\nPassengers=40\n";
    }
    const auto num = [&](const char* k, float d) { char b[40]; GetPrivateProfileStringA(MOD_FILE, k, "", b, sizeof b, f.c_str()); return *b ? float(atof(b)) : d; };
    g_set.on = num("Enabled", 1) != 0;
    g_set.size = std::clamp(num("Size", 1.f), 0.5f, 2.f);
    g_set.burnMinutes = std::clamp(num("BurnMinutes", 5.f), 0.2f, 30.f);
    g_set.impactKmh = std::clamp(num("ImpactKmh", 45.f), 15.f, 300.f);
    g_set.passengers = std::clamp(int(num("Passengers", 40)), 0, 100), g_set.damage = num("Damage", 1) != 0, g_set.shake = num("Shake", 1) != 0, g_set.dented = num("Dents", 1) != 0, wreck::g_flat = num("Bent", 0) == 0, g_set.joints = num("Joints", 1) != 0, g_blast = std::clamp(float(num("Blast", 0.25)), 0.05f, 1.5f), g_set.broken = num("BreakApart", 0) != 0, g_set.crater = num("Crater", 1) != 0, g_set.delay = std::clamp(num("BlowAfter", 20.f), 1.f, 300.f), g_set.brigade = num("Brigade", 1) != 0;
}

// ---- Small maths ----
Vector3 operator+(Vector3 a, Vector3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
Vector3 operator-(Vector3 a, Vector3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
Vector3 operator*(Vector3 a, float k) { return V(a.x * k, a.y * k, a.z * k); }
float len(Vector3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
float rnd(float a, float b) { return a + (b - a) * float(rand()) / float(RAND_MAX); }
bool same(const Entity& a, const Entity& b) { return a.a == b.a && a.b == b.b; }
Vector3 pos(const Entity& e) { return ENTITY::GET_ENTITY_COORDS(e, TRUE); }
// VISE makes a thing and then looks for it close to the place: one that was pushed aside, or that's too big for the place, it calls failed, and it stays behind with nobody to look after it.
// So there it's looked for once more here, in the list of all there is: the nearest one of its kind that wasn't there before.
template <class F> BOOL make(int kind, uint64_t key, Vector3 at, Entity* out, F how) {
#ifdef LAB
    vh::lastNative = 0xAAA0000 + unsigned(kind);
#endif
    static const bool vise = GetModuleHandleA("vise_core.dll") != nullptr;
    if (!vise) return how();
    const auto all = [&] { std::vector<Entity> v(2048); v.resize(size_t(std::max(0, std::min(2048, worldGetAll(kind, v.data(), 2048))))); return v; };
    const std::vector<Entity> had = all();
    if (how()) return TRUE;
    float least = 90.f;
    for (int i = 0; i < 20 && least >= 90.f; ++i) {
        WAIT(0);
        for (const Entity& e : all()) {
            if (vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e) != key || std::any_of(had.begin(), had.end(), [&](const Entity& o) { return same(o, e); })) continue;
            if (const float d = len(pos(e) - at); d < least) least = d, *out = e;
        }
    }
    return least < 90.f;
}
// What VISE's own spawnVehicle makes belongs to no script, and the game lets nobody take it away again (engines, wrecks: they stayed for good). VISE 1.x can also have the game make one
// the usual way, as its scripts do, and says which one it is.
BOOL makeProperly(uint64_t how, uint64_t key, Vector3 at, float h, Entity* out) {
    const uint64_t kResult = 0x5649534554525231ull, kRelease = 0x5649534554525831ull;  // VISE::_CREATE_RESULT, VISE::_CREATE_RELEASE
    static const bool vise = GetModuleHandleA("vise_core.dll") != nullptr;
    if (!vise || !nativeExists(how) || !nativeExists(kResult)) return FALSE;
    vh::invoke<void>(0x9DB903CF05D701C5ull, key, FALSE);  // (REQUEST_MODEL and HAS_MODEL_LOADED, with the whole key)
    for (int i = 0; i < 300 && !(vh::invoke<BOOL>(0x622A2E49ED7C4747ull, key) & 0xFF); ++i) WAIT(0);
    const uint32_t id = vh::invoke<uint32_t>(how, key, at, h);
    if (!id) return FALSE;
    struct { uint64_t state; Entity e; } r{};
    for (int i = 0; i < 300; ++i) {
        WAIT(0);
        nativeInit(kResult), nativePush64(id);
        memcpy(&r, nativeCall(), sizeof r);
        if (int(r.state) != 1) break;
    }
    vh::invoke<uint32_t>(kRelease, id);
    if (int(r.state) != 2 || !(ENTITY::DOES_ENTITY_EXIST(r.e) & 0xFF)) return FALSE;
    *out = r.e;
    return TRUE;
}
BOOL makeVehicle(uint64_t k, Vector3 at, float h, Vehicle* o) { return makeProperly(0x5649534554525631ull, k, at, h, o) || make(VH_WORLD_VEHICLES, k, at, o, [&] { return spawnVehicle(k, at, h, o); }); }
BOOL makePed(uint64_t k, Vector3 at, float h, Ped* o) { return make(VH_WORLD_PEDS, k, at, o, [&] { return spawnPed(k, at, h, o); }); }
// (Not looked for again: to list them VISE gives every object there is a number of its own, thousands, and with no numbers left the game stops.)
BOOL makeObject(uint64_t k, Vector3 at, Object* o) { return spawnObject(k, at, o); }
// The ground under a place (looked for from a little above it, so that a roof over it doesn't count), and whether it's water.
Entity g_under{};  // what the last such ray met, nothing for the map itself
int g_frames = 0, g_rays = 0;  // tests: say which frames took long
bool g_airFix = true;  // tests: 0 as it was
bool g_guess = false;  // the last answer is a rough one: the ground isn't loaded there (some 200 m from you)
float ground(Vector3 at, bool* water = nullptr, const Entity& but = Entity{}, bool raysOnly = false) {
    // A ray at the map only: the game's own ground search finds the aircraft itself.
    alignas(16) uint32_t hit[4] = {}, ent[4] = {};
    alignas(16) float end[4] = {}, n[4] = {}, w[4] = {};
    Vector3 from = at;
    g_under = Entity{};
    from.z += 12.f;
    float z = at.z - 500.f;
    g_guess = false;
    for (int i = 0; i < 3 && z < at.z - 499.f; ++i) {  // now and then a ray finds nothing although the ground is there: again, a little beside
        ++g_rays;
        const float a = 0.7f * float(i);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(from.x + a, from.y, from.z), V(at.x + a, at.y + a, at.z - 400.f), 1, but, 7);
        if (h && vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(n), reinterpret_cast<uint64_t>(ent), FALSE) == 2 && (hit[0] & 0xFF)) z = end[2];
    }
    if (z > at.z - 499.f) std::memcpy(&g_under, ent, std::min(sizeof g_under, sizeof ent));
    if (z < at.z - 499.f && !raysOnly) {  // (this one finds the aircraft's own cabin too, high in the air: not for whether it touches the ground) right under an airliner that blows up in this very moment no ray finds it: another kind of look down does
        alignas(16) float q[4] = {-9999};
        if (int(WATER::TEST_VERTICAL_PROBE_AGAINST_ALL_WATER(from, 1, reinterpret_cast<Any>(q))) == 2 && std::isfinite(q[0]) && q[0] > -200.f && q[0] < from.z) z = q[0];
        // Far above the rough height it's the aircraft's own cabin: a 747 130 m up stood 5 m above "the ground", and burnt there as if it were standing.
        if (g_airFix && z > at.z - 499.f && z > PATHFIND::GET_APPROX_FLOOR_FOR_POINT(at.x, at.y) + 40.f) z = at.z - 500.f;
    }
    if (g_airFix && z < at.z - 499.f && !raysOnly) {
        const float rough = PATHFIND::GET_APPROX_FLOOR_FOR_POINT(at.x, at.y);  // on the airport 1 to 1.8 m too low
        if (std::isfinite(rough) && rough > -60.f && rough + 1.8f < from.z) z = rough + 1.8f, g_guess = true;
    }
    // The water is asked for from the bottom up: from above, the aircraft itself would be in the way.
    const Vector3 low = V(at.x, at.y, z > at.z - 399.f ? z + 0.5f : from.z);
    const bool wet = (WATER::GET_WATER_HEIGHT(low, reinterpret_cast<Any>(w)) & 0xFF) && std::isfinite(w[0]) && w[0] > z + 1.f && w[0] < from.z + 30.f;
    if (water) *water = wet;
    return wet ? w[0] : z;
}

// The game's own object of an entity (build 1.0.2.1), 0 when there is none.
uint64_t objectOf(const Entity& e) {
    alignas(16) uint64_t id[2] = {uint64_t(e.a), uint64_t(e.b)};
    __try {
        return reinterpret_cast<uint64_t(__fastcall*)(const void*)>(reinterpret_cast<uint64_t>(getGameBase()) + 0x007BA630)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// One part of an aircraft (build 1.0.2.1): whether what hangs on this bone can come off and is still on, and taking it off, the way the game breaks off a door.
// What comes off is an object of its own then.
bool partOn(uint64_t v, int bone) {
    __try { return reinterpret_cast<bool(__fastcall*)(uint64_t, int)>(reinterpret_cast<uint64_t>(getGameBase()) + 0x4FD0040)(v, bone); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uint64_t partOff(uint64_t v, int bone) {
    __try { return reinterpret_cast<uint64_t(__fastcall*)(uint64_t, int)>(reinterpret_cast<uint64_t>(getGameBase()) + 0x5C1AF20)(v, bone); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
}

// Memory the graphics card reads and we write: from the game's own device (image+0x75DF048), where a program's data usually comes from as well.
struct Card { void* at = nullptr; uint64_t gpu = 0; void* what = nullptr; };
long cardRaw(void* dev, const void* heap, const void* desc, Card* c) {
    __try {
        static const uint8_t kResource[16] = {0xbe, 0x42, 0x64, 0x69, 0x2e, 0xa7, 0x59, 0x40, 0xbc, 0x79, 0x5b, 0x5c, 0x98, 0x04, 0x0f, 0xad};
        long r = (*reinterpret_cast<long(__stdcall***)(void*, const void*, int, const void*, int, const void*, const void*, void**)>(dev))[27](dev, heap, 0, desc, 0xAC3, nullptr, kResource, &c->what);
        if (r < 0 || !c->what) return r ? r : -1;
        r = (*reinterpret_cast<long(__stdcall***)(void*, unsigned, const void*, void**)>(c->what))[8](c->what, 0, nullptr, &c->at);
        if (r < 0) return r;
        c->gpu = (*reinterpret_cast<uint64_t(__stdcall***)(void*)>(c->what))[11](c->what);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return long(GetExceptionCode()); }
}
long cardMemory(size_t bytes, Card* c) {
    void* dev = *reinterpret_cast<void**>(reinterpret_cast<uint64_t>(getGameBase()) + 0x75DF048);
    if (!dev) return -1;
    struct { int type = 2, page = 0, pool = 0; unsigned make = 1, see = 1; } heap;  // upload
    struct { int dim = 1; uint64_t align = 0, width = 0; unsigned height = 1; uint16_t depth = 1, mips = 1; int format = 0; unsigned count = 1, quality = 0; int layout = 1, flags = 0; } desc;
    desc.width = bytes;
    return cardRaw(dev, &heap, &desc, c);
}

#include "wreck.h"

// ---- A crash ----
struct Loop { int h; double until; bool big; float lick = 0; double next = 0; Vector3 off{}; bool inside = false, stands = false; float foot = 0; };
struct Event { double at; std::function<void()> what; };
struct Crash { bool low = false, calm = false; double roofAt = 0; Vector3 aim{};  // low: an engine fire; calm: it only burns, where the fire brigade comes, and isn't blown up at the end; roofAt: when its roof began to burn
    Entity v{};
    bool roof = false;  // it has the two openings
    bool heli = false;
    bool plain = false;        // the game's own explosion, nothing added
    float front = 10, back = -10, bottom = -2;
    Vector3 at{}, dir{};       // where it hit, and the way it went (level)
    float s = 1, length = 20, span = 20, speed = 0;  // s: effects' size; an airliner of 70 m is 1
    int throwing = 0;          // things that are still to fly out of it
    Vector3 last{}; double lastAt = 0;  // on its way down
    double t0 = 0, still = 0, pilotsFire = 0;  // pilotsFire: until when the cockpit burns
    bool wet = false, air = false, grounded = false;
    bool fell = false;         // it came down on the ground, at speed: only then the ground gives way, all along its way
    Vector3 hitAt{};           // where it first touched it
    bool putOut = false;       // by the fire brigade: nothing new burns on it
    bool wheelsBurn = false;   // there's a fire at its wheels
    bool slow = false;         // it burnt for a while before it blew up: its openings are there already
    float firstAt = 0;         // where it was hit; then where the first opening is
    float otherAt = 1e9f;
    std::vector<Loop> loops;
    std::vector<Event> events;
    std::vector<int> trail;    // on the falling aircraft
    float ground = -1e5f;      // how high the ground is there
    double lightUntil = 0;
    int blast = 8;  // the explosion the game is told of: 8 its own of an aircraft, which tears off whatever can come off; 4 a rocket's, which doesn't
    std::vector<Entity> things;  // luggage, sheet metal and rubble thrown about
};
std::deque<Crash> g_crashes;  // a deque: what's in it stays where it is
void later(Crash& c, double in, std::function<void()> f) { c.events.push_back({now() + in, std::move(f)}); }
void burn(Crash& c, const char* n, Vector3 at, float scale, double seconds, bool big = false) {
    if (c.loops.size() >= 36 || c.putOut) return;
    if (big) at.z -= 0.5f * scale;  // the column's fire starts that much above where it's put
    const int h = fx::loop(n, at, scale);
    if (h > 0) c.loops.push_back({h, now() + seconds, big});
}
struct Ours { Vector3 at; double t; };
std::vector<Ours> g_ours;  // explosions of our own: no rockets
void ours(Vector3 at) {
    const double t = now();
    while (!g_ours.empty() && g_ours.front().t < t - 1.5) g_ours.erase(g_ours.begin());
    g_ours.push_back({at, t});
}
void bang(Vector3 at, int type, float k, bool seen) {
    ours(at);
    FIRE::ADD_EXPLOSION(at, type, g_set.damage ? k : 0.f, TRUE, seen ? FALSE : TRUE, g_set.shake ? 1.f : 0.f);
}
void shake(Vector3 at, float s) {
    if (!g_set.shake) return;
    const float d = len(pos(me()) - at), k = 2.2f * s * std::clamp(1.f - d / 450.f, 0.f, 1.f);
    if (k > 0.05f) CAM::SHAKE_GAMEPLAY_CAM(int(joaat("JOLT_SHAKE")), k);
}
constexpr int kBlast = 8;  // the game's explosion of an aircraft

// A fire that stays on the wreck, wherever it slides.
void burnOn(Crash& c, const char* n, Vector3 off, float scale, double seconds) {
    if (c.putOut || c.loops.size() >= 36 || !ENTITY::DOES_ENTITY_EXIST(c.v)) return;
    off.z -= 0.62f * scale;
    const int h = fx::on(n, c.v, off, scale);
    if (h > 0) c.loops.push_back({h, now() + seconds, true});
}
// The fast fire with the thick black smoke: its foot stays where it is in any wind (the narrow flames from before, ..._fracking, were blown out of the openings, metres off). About 1.3 x 1.5 m at scale 1.
constexpr const char* kFire = "ent_amb_fire_refinery_stack";
float g_fire[4] = {2.5f, 0.85f, 0.8f, 0.6f};  // the openings', the wheels', the cockpit's; how high in the opening it starts
bool blaze(Crash& c, Vector3 off, float scale, double seconds, bool stands = false, Vector3 rot = {}) {
    if (c.putOut || c.loops.size() >= 60 || !ENTITY::DOES_ENTITY_EXIST(c.v)) return false;
    off.z -= 0.62f * scale;
    const int h = fx::on(kFire, c.v, off, scale, rot);
    if (h <= 0) return false;
    c.loops.push_back({h, now() + seconds * rnd(0.85f, 1.f), true}), c.loops.back().off = off, c.loops.back().stands = stands, c.loops.back().foot = 0.62f * scale;
    return true;
}
// Burnt: soot on every coat of paint it has.
void char_(const Entity& v) {
    static const uint32_t soot[5] = {0x0A0A0A, 0x14110F, 0x0A0A0A, 0x1C1713, 0x0A0A0A};
    for (int i = 0; i < 5; ++i) { uint32_t p = 0, col = 0; float d = 0; vehiclePaintNearest(v, i + 1, soot[i], &p, &col, &d); }
    addVehiclePart(v, 0x7AD513E8);  // the finish without any shine (Paint Type 2)
}
// Objects of the game's, by model key: what an airliner carries, and what's left of it.
constexpr uint64_t kLuggage[] = {0x87B85BA00CF6BC27ull, 0x114059E6EB99674Full, 0xDA0110C576F044D2ull, 0xF778F0123F159C8Bull, 0xE1DA1229A16F3C26ull, 0xDC2D10A0B23CD941ull, 0xBF0B2E30DD2F6181ull, 0x96996273077A3C16ull, 0x29C654CCB241FF05ull, 0x246EB1E172DE1536ull};
constexpr uint64_t kScrap[] = {0xE402052CD5382EF2ull, 0x9EB6565D74FBDE58ull};  // sheet metal
// Loading what flies out of it takes seconds, and spawnObject waits for that: everything else stood still meanwhile. So it's asked for while an aircraft is near, and
// what isn't there in time stays away.
void wantModel(uint64_t k) { vh::invoke<void>(0x9DB903CF05D701C5ull, k, FALSE); }  // the numbers of models have 64 bits
bool hasModel(uint64_t k) { return (vh::invoke<uint32_t>(0x622A2E49ED7C4747ull, k) & 0xFF) != 0; }
void loadParts() {
    for (uint64_t k : kScrap) wantModel(k);
    for (uint64_t k : kLuggage) wantModel(k);
}
// Making one waits for a frame or two of the game's: thirty of them, and everything else of a crash came two seconds late. So that is done beside it, by a script of its own.
struct Throw { Crash* c; uint64_t key; Vector3 at, vel; float fire; double until; };
std::deque<Throw> g_throws;
float g_throwGap = 0.2f, g_throwShare = 0.5f;  // one after the other, that many seconds apart: many at once cost the game a fifth of its frames
void throwNow(Crash& c, uint64_t key, Vector3 at, Vector3 vel, float fire);
bool known(const Crash* c) { for (const Crash& o : g_crashes) if (&o == c) return true; return false; }
void thrower() {
    for (;;) {
        WAIT(0);
        while (!g_throws.empty()) {
            const Throw t = g_throws.front();
            g_throws.pop_front();
            if (known(t.c) && now() < t.until) throwNow(*t.c, t.key, t.at, t.vel, t.fire);
            if (known(t.c)) --t.c->throwing;
            const double from = now();
            while (now() < from + g_throwGap) WAIT(0);
        }
    }
}
void throwOne(Crash& c, uint64_t key, Vector3 at, Vector3 vel, float fire = 0, int tries = 0) {
    if (g_cut & 1) return;
    if (!hasModel(key)) {
        wantModel(key);
        Crash* p = &c;
        if (tries < 12) later(c, 0.12, [=] { throwOne(*p, key, at, vel, fire, tries + 1); });
        return;
    }
    ++c.throwing, g_throws.push_back({&c, key, at, vel, fire, now() + 4});
}
void throwNow(Crash& c, uint64_t key, Vector3 at, Vector3 vel, float fire) {
    Object o{};
    if (!makeObject(key, at, &o)) return;
    if (!known(&c)) { ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&o)); return; }
    ENTITY::SET_ENTITY_ROTATION(o, V(rnd(-3, 3), rnd(-3, 3), rnd(-3, 3)), 2, TRUE);
    PHYSICS::ACTIVATE_PHYSICS(o);
    ENTITY::SET_ENTITY_VELOCITY(o, vel);
    c.things.push_back(o);
    if (fire <= 0) return;
    // it flies burning, and burns on where it came down
    const int h = fx::on("ent_amb_fire_landfill", o, V(0, 0, 0), fire * 0.8f);
    if (h > 0) c.trail.push_back(h);
    Crash* p = &c;
    auto look = std::make_shared<std::function<void(int)>>();
    *look = [=](int n) {
        if (!ENTITY::DOES_ENTITY_EXIST(o)) { fx::stop(h, false); return; }
        if (n < 14 && ENTITY::GET_ENTITY_SPEED(o) > 0.6f) { later(*p, 0.5, [=] { (*look)(n + 1); }); return; }
        fx::stop(h, false);
        const Vector3 q = pos(o);
        const double t = 60 * g_set.burnMinutes * rnd(0.45f, 1.f);
        if (!p->roof && rand() % 4 == 0) burn(*p, "ent_amb_fire_refinery_stack", q, fire * rnd(0.8f, 1.2f), t, true);  // columns of smoke in front of each other are what costs most
        else burn(*p, "ent_amb_fire_landfill", q, fire * 1.3f, t);
    };
    later(c, 1.2, [=] { (*look)(0); });
}

// Its hull breaks: how high each end is over the ground is how far that piece falls.
void breakUp(const Entity& v, float span, float length, float front, float back, float bottom, bool heli, float seed, float firstAt = 1e9f) {
    if (!g_set.dented && !g_set.broken) return;
    const auto gap = [&](float y) {
        const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, y, 0)), low = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, y, bottom));
        const float up = q.z - ground(q, nullptr, v) - 0.065f * length;
        return low.z < q.z ? std::clamp(up, 0.f, 0.12f * length) : 0.f;  // upside down: it lies where it is
    };
    // the wing that comes off: the lower one
    const Vector3 one = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(span * 0.38f, 0, 0)), other = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(span * -0.38f, 0, 0));
    const float side = std::fabs(one.z - other.z) < 0.5f ? (rand() & 1 ? 1.f : -1.f) : one.z < other.z ? 1.f : -1.f;
    const Vector3 tip = side > 0 ? one : other;
    const Vector3 mid = pos(v), below = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, 0, -5));
    const float high = mid.z - ground(mid, nullptr, v), under = below.z < mid.z - 4 && high > 0 ? -high : -1e9f;  // how low the ground is under it
    wreck::start(v, heli, seed, gap(front * 0.6f), gap(back * 0.6f), g_set.broken, g_set.broken ? side : 0.f, tip.z - ground(tip, nullptr, v) > 0 ? -(tip.z - ground(tip, nullptr, v)) : 0.f, nullptr, under, firstAt);
}
// Soot of the game's own: any of its explosions leaves some on what's near, softly, and it stays there. Unseen, unheard and harmless ones, close together round where it
// burnt, a few each frame.
struct Smut { Entity v; Vector3 at; bool world = false; };
std::deque<Smut> g_soot;
int g_smut = 11, g_smutSeen = 0;
float g_smutHull = 0.8f;
float g_smutHurt = 1.f;  // how large the mark gets goes by this, too: with none there's no mark
void scorch(const Entity& v, int layers = 5, float only = 1e9f) {  // only: round the opening that lies there
    const wreck::Shape* s = wreck::shapeOf(v);
    if (!s) return;
    const float r = s->r;
    for (int again = 0; again < layers; ++again)  // each lies over the last: darker, and ragged
        for (size_t i = 0; i < s->rim.size(); ++i) {
            const wreck::P& p = s->rim[i];
            if (p.z < -1e8f || (only < 1e8f && i / 26 < s->open.size() && std::fabs(s->open[i / 26].y - only) > 0.1f)) continue;
            const float dz = p.z - s->zc, rho = std::sqrt(p.x * p.x + dz * dz) + 0.05f, off = rnd(0.02f, 0.12f) * r, w = (float(i % 26) + 0.5f) / 26 * 6.2832f - 3.1416f;
            const float round = std::atan2(p.x, dz) + std::sin(w) * off / rho;  // a little away from the opening
            Vector3 at = V(std::sin(round) * rho, p.y + std::cos(w) * off, s->zc + std::cos(round) * rho);
            if (wreck::moved(v, &at)) g_soot.push_back({v, at});
        }
    if (only > 1e8f) for (const wreck::P& f : s->fires)
        for (int i = 0; i < 2; ++i) { Vector3 at = V(f.x + rnd(-0.2f, 0.2f) * r, f.y + rnd(-0.3f, 0.3f) * r, f.z + rnd(-0.3f, 0.3f) * r); if (wreck::moved(v, &at)) g_soot.push_back({v, at}); }
    logf("soot: %zu marks", g_soot.size());
}
void blackPit(const wreck::Hollow& p) {  // the game's own scorch in the crater and round it
    const float half = (p.to - p.from) / 2, mid = (p.to + p.from) / 2;
    const int n = p.r < 4 ? 5 : 16 + std::min(28, int(6 * half / p.r));
    for (int i = 0; i < n; ++i) {
        const float a = float(i) * 2.4f, d = i % 16 < 3 ? 0.25f * p.r : i % 16 < 9 ? 0.75f * p.r : 1.25f * p.r, t = half * (n > 16 ? 2 * (float(i) + 0.5f) / float(n) - 1 : 0.f);
        const float e = t / (half + p.r), k = std::sqrt(1 - e * e), x = p.x + k * d * std::cos(a) + (mid + t) * p.dx, y = p.y + k * d * std::sin(a) + (mid + t) * p.dy;
        g_soot.push_back({Entity{}, V(x, y, p.level(x, y) + wreck::pitAt(p, x, y, false) + 0.1f), true});
    }
}
struct Unscorched { Entity v; double until; int layers = 5; float only = 1e9f; };
std::vector<Unscorched> g_unscorched;  // the bent model comes a few seconds after the blast: its marks wait for it
void sootOn() {
    for (size_t i = 0; i < g_unscorched.size();) {
        const Unscorched u = g_unscorched[i];
        const bool ready = ENTITY::DOES_ENTITY_EXIST(u.v) && wreck::shapeOf(u.v);
        if (ready) scorch(u.v, u.layers, u.only);
        if (ready || now() > u.until) g_unscorched.erase(g_unscorched.begin() + ptrdiff_t(i)); else ++i;
    }
    for (int i = 0; i < 4 && !g_soot.empty(); ++i) {
        const Smut s = g_soot.front();
        g_soot.pop_front();
        if (!s.world && !ENTITY::DOES_ENTITY_EXIST(s.v)) continue;
        const Vector3 at = s.world ? s.at : ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(s.v, s.at);
        if (len(at - pos(me())) > (s.world ? 14 : 5)) ours(at), FIRE::ADD_EXPLOSION(at, g_smut, s.world ? g_smutHurt : g_smutHull * g_smutHurt, FALSE, g_smutSeen ? FALSE : TRUE, 0.f);
    }
}
// The wings, the tail and the wheels that came off are objects of the game's own, which it lists nowhere: they're found by rays from above, a few each frame, and made as
// heavy as the wreck (one rocket threw a wing 11 m).
struct Loose { Entity of{}; Vector3 at{}; uint64_t model = 0; float reach = 0; int i = 0, pass = 0; double next = 0; };
std::vector<Loose> g_loose;
void weigh(Entity v, float length, bool part = false);
bool weighed(const Entity& v);
uint64_t modelOf(const Entity& e) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e); }
void looseParts() {
    const double t = now();
    for (size_t k = 0; k < g_loose.size();) {
        Loose& l = g_loose[k];
        if (!ENTITY::DOES_ENTITY_EXIST(l.of) || l.pass > 3) { g_loose.erase(g_loose.begin() + ptrdiff_t(k)); continue; }
        ++k;
        if (t < l.next) continue;
        if (l.i == 0) l.at = pos(l.of);
        const float step = 2.5f;
        const int n = int(2.f * l.reach / step) + 1;
        for (int many = 0; many < 50 && l.i < n * n; ++many, ++l.i) {
            const float x = l.at.x - l.reach + step * (float(l.i % n) + 0.4f * float(l.pass & 1)), y = l.at.y - l.reach + step * (float(l.i / n) + 0.4f * float(l.pass >> 1));
            alignas(16) uint32_t hit[4] = {};
            alignas(16) Entity e{};
            alignas(16) float end[4] = {}, no[4] = {};
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(x, y, l.at.z + 25.f), V(x + 0.1f, y + 0.1f, l.at.z - 25.f), 511, l.of, 7);
            if (!h || vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(no), reinterpret_cast<uint64_t>(&e), FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            if (!(e.a || e.b) || same(e, l.of) || weighed(e) || !ENTITY::DOES_ENTITY_EXIST(e) || (ENTITY::GET_ENTITY_TYPE(e) & 0xFF) != 3) continue;
#ifdef LAB
            logf("loose: %llX model %llX, the aircraft's %llX, at %.1f %.1f %.1f", (unsigned long long)e.b, (unsigned long long)modelOf(e), (unsigned long long)l.model, end[0], end[1], end[2]);
#endif
            if (modelOf(e) == l.model) weigh(e, 20.f, true);
        }
        if (l.i >= n * n) l.i = 0, ++l.pass, l.next = t + 1.5 * l.pass;
    }
}
// Out of the cockpit's panes: two in front and one on either side, each licking outwards and up. Every aircraft's burns, whichever way its fire began, and at once: it needs no new hull.
void cockpitBurns(Crash& c, double burnFor) {
    wreck::P mid; float wide = 0;
    if (!ENTITY::DOES_ENTITY_EXIST(c.v) || !wreck::cockpitOf(c.v, &mid, &wide)) return;
    for (const Crash& o : g_crashes) if (same(o.v, c.v) && now() < o.pilotsFire) return;  // it does already: one that came down burns once more when it's shot at
    const wreck::Shape* s = wreck::shapeOf(c.v);
    int lit = 0;
    for (int i = 0; i < 4; ++i) {
        const float side = i & 1 ? -1.f : 1.f;
        Vector3 at = i < 2 ? V(side * 0.38f * wide, mid.y + 0.24f * wide, mid.z) : V(side * wide, mid.y - 0.33f * wide, mid.z + 0.03f * wide);
        float turn = 0;
        if (s && !wreck::moved(c.v, &at, &turn)) continue;
        if (i < 2) { if (blaze(c, at + V(0, 0, 0.35f * wide), g_fire[2] * wide, burnFor, false, V(-0.35f, 0, -side * 0.2f + turn))) ++lit; continue; }
        const int h = fx::on("ent_amb_fire_int_fireplace", c.v, at - V(0, 0, 0.3f * wide), 1.6f * wide);  // at the side panes, without smoke
        if (h > 0) c.loops.push_back({h, now() + burnFor * rnd(0.85f, 1.f), true}), ++lit;
    }
    if (lit) c.pilotsFire = now() + 0.8 * burnFor;
    logf("the cockpit burns: %d of 4 flames, at y %.1f, %.2f wide", lit, mid.y, wide);
}
// Fire that shoots out of the cabin's windows and the torn ends, once the hull has broken.
void burnOut(Crash& c, double burnFor, int tries = 0, int what = 7, float soonAt = 1e9f) {  // what: 1 the cockpit, 2 the openings (only the one at soonAt, which isn't open yet), 4 the rest
    if (!ENTITY::DOES_ENTITY_EXIST(c.v)) return;
    const bool soon = soonAt < 1e8f;
    if (what & 1) what &= ~1, cockpitBurns(c, burnFor);
    if (!what) return;
    const wreck::Shape* s = soon ? wreck::planOf(c.v) : wreck::shapeOf(c.v);
    if (!s) {  // the openings aren't there yet: its models may take the game some seconds
        Crash* p = &c;
        if (tries < 400 && burnFor > 20) burnFor -= 0.3, later(c, 0.3, [=] { burnOut(*p, burnFor, tries + 1, what, soonAt); });
        return;
    }
    const float r = s->r;
    const auto jet = [&](Vector3 at, float scale, float up, float yaw, double t) {
        float turn = 0;
        if (c.loops.size() >= 36 || (!soon && !wreck::moved(c.v, &at, &turn))) return;
        const int h = fx::on("ent_amb_kit_amo_fire_window", c.v, at, scale, V(up, 0, yaw + turn));
        if (h > 0) c.loops.push_back({h, now() + t, false});
    };
    const auto pile = [&](Vector3 at, float scale, double t) {  // a column of fire and smoke from a torn end
        if (wreck::moved(c.v, &at)) burnOn(c, "ent_amb_fire_refinery_stack", at, scale, t);
    };
    const float half = 1.5708f;
    const auto g = s->glass;
    const std::vector<wreck::Opening>& all = soon && !s->next.empty() ? s->next : s->open;
    for (size_t i = 0; i < all.size(); ++i) {  // out of the openings in the roof: a row of narrow flames that shoot straight up, together about as large as the opening
        const wreck::Opening& o = all[i];
        if (!(what & 2) || (soon && std::fabs(o.y - soonAt) > 0.1f)) continue;
        const float side = i & 1 ? 1.f : -1.f, wide = std::sin(std::min(1.5f, o.across)) * r;
        int lit = 0;
        const float scale = g_fire[0] * wide;
        const int n = std::clamp(int(std::lround(2.f * o.along / (1.2f * scale))), 1, 3);  // as many in a row as cover it
        for (int k = 0; k < n; ++k) {
            const float f = (float(k) + 0.5f) / float(n) * 2.f - 1.f;
            Vector3 at = V(side * wide * (k & 1 ? -0.15f : 0.15f), o.y + o.along * 0.9f * f, s->zc + g_fire[3] * r);
            if (!soon && !wreck::moved(c.v, &at)) continue;
            if (blaze(c, at, scale * rnd(0.92f, 1.08f), burnFor)) ++lit;
        }
#ifdef LAB
        logf("fire: opening %d at y %.1f, half %.1f long, %.1f wide, %d of %d flames, %d loops in all", int(i), o.y, o.along, wide, lit, n, int(c.loops.size()));
#endif
    }
    if (!(what & 4)) return;
    if (s->len > 25) {
        for (int i = 0; i < 2; ++i) {  // a window on either side
            const float side = i & 1 ? 1.f : -1.f, y = s->lo.y + s->len * rnd(0.36f, 0.62f);
            jet(V(side * 0.97f * r, y, s->zc + 0.1f * r), rnd(0.65f, 0.95f) * r, 0.25f, -side * half, burnFor * rnd(0.6f, 1.f));
        }
    }
    if (s->cut[0] < 1e8f) pile(V(0, s->cut[0] + 0.5f * r, s->zc - 0.6f * r), 1.5f * r, burnFor * 0.9);
    if (s->cut[1] > -1e8f) pile(V(0, s->cut[1] - 0.5f * r, s->zc - 0.6f * r), 1.3f * r, burnFor * 0.7);
    if (s->wing != 0) pile(V(s->wingAt.x + s->wing * 1.f * r, s->wingAt.y, 0), 1.3f * r, burnFor * 0.85);
}
// In the fire, as soon as it lies still: only then is it known how far each piece has to fall.
void roofBursts(Crash* p, int which, int tries);
void breakWhenStill(Crash* p, double burnFor, int n = 0) {
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    if (n < 12 && ENTITY::GET_ENTITY_SPEED(p->v) > 3.f) { later(*p, 0.2, [=] { breakWhenStill(p, burnFor, n + 1); }); return; }
    if (p->length > 14) { Loose l; l.of = p->v, l.model = modelOf(p->v), l.reach = 0.75f * std::max(p->length, p->span), l.next = now() + 0.8; g_loose.push_back(l); }
    if (p->slow) { burnOut(*p, burnFor, 0, 4); return; }
    breakUp(p->v, p->span, p->length, p->front, p->back, p->bottom, p->heli, rnd(1.f, 90.f));
    for (int i = 0; i < 2; ++i) later(*p, 0.3 + 0.5 * i, [=] { fx::once("exp_grd_veh_car", pos(p->v), 6.5f * p->s * g_blast); });  // over it while it breaks
    later(*p, 1.4, [=] { g_unscorched.push_back({p->v, now() + 20}); });
    if (!(g_cut & 8)) later(*p, 1.6, [=] { burnOut(*p, burnFor); });
    later(*p, 3.0, [=] { if (ENTITY::DOES_ENTITY_EXIST(p->v) && !wreck::holds(p->v)) char_(p->v); });  // its shape couldn't be changed: black all over, at least
}
// The ground gives way under the whole belly, where it has come to lie; the wreck sinks into that.
void sink(const wreck::Hollow& p);
// Where the ground gives way the wheels go: it lies on its belly, in the furrow it makes.
void wheelsOff(const Entity& v) {
    const uint64_t o = objectOf(v);
    if (!o) return;
    int n = 0;
    for (const char* g : {"gear_f", "gear_rl", "gear_rr", "gear_lm1", "gear_rm1"}) {
        const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(v, int(joaat(g)));
        if (b > 0 && partOn(o, b)) partOff(o, b), ++n;
    }
    logf("wheels: %d legs broke off", n);
}
// Where the engines of an airliner are, as it sees it. Those of the 747's outer ones and inner ones were measured; others have the bones, or none.
std::vector<Vector3> enginesOf(const Crash& c) {
    std::vector<Vector3> out;
    if (modelOf(c.v) == 0x719E595BD68E4625ull) for (float side : {-1.f, 1.f}) out.push_back(V(side * 13.9f, 10.2f, -6.9f)), out.push_back(V(side * 23.f, 1.5f, -6.1f));
    else if (modelOf(c.v) == 0xC4B9356855245200ull) out = {V(-7.3f, 5.2f, -2.6f), V(7.3f, 5.2f, -2.6f)};  // the smaller airliner: it has one bone for both
    else if (c.length > 16) for (const char* n : {"engine_l", "engine_r"}) {
        const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(c.v, int(joaat(n)));
        if (b <= 0) continue;
        const Vector3 o = pos(c.v), d = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(c.v, b) - o;
        const auto along = [&](Vector3 w) { const Vector3 u = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, w) - o; return d.x * u.x + d.y * u.y + d.z * u.z; };
        const Vector3 q = V(along(V(1, 0, 0)), along(V(0, 1, 0)), along(V(0, 0, 1)));
        if (std::fabs(q.x) > 0.1f * c.span) out.push_back(q);  // not those beside the tail
    }
    return out;
}
bool givesWay(const Crash& c) { return c.fell && !c.wet && !c.heli && c.s > 0.12f * g_set.size && g_set.crater; }
bool onField(Vector3 at);  // on the airport's open ground
// The furrow: seen as soon as may be behind the aircraft while it still slides, longer as it goes on; once it lies still it's done, under the whole belly, and one can fall into it.
void furrow(Crash* p, wreck::Hollow h, int n) {
    Crash& c = *p;
    if (!ENTITY::DOES_ENTITY_EXIST(c.v)) return;
    const Vector3 mid = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, V(0, (c.front + c.back) / 2, 0)), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(c.v);
    const float speed = ENTITY::GET_ENTITY_SPEED(c.v);
    const bool still = n >= 48 || speed < 2.f;
    ground(mid, nullptr, c.v);
    if (g_guess) {  // the ground there isn't loaded: made when you come nearer
        if (now() - c.t0 < 600) later(c, still ? 1.0 : 0.3, [=] { furrow(p, h, still ? n : n + 1); });
        return;
    }
    const float flat = std::hypot(fw.x, fw.y), wayX = mid.x - c.hitAt.x, wayY = mid.y - c.hitAt.y, way = std::hypot(wayX, wayY);
    float along = wayX * h.dx + wayY * h.dy;
    const float off = std::fabs(wayX * h.dy - wayY * h.dx), begins = -0.25f * c.length + 0.6f * h.r;
    const bool first = h.to <= h.from;
    if (!still) {
        // where it will be once this is ready
        const float to = first ? std::max(along + speed * 0.5f, begins + 0.55f * c.length) : along + speed * 0.9f;  // the first under the belly at once: waited for until it had slid half its length, it came late
        if (!wreck::busy(h.id) && (first || along > h.to + 8)) {
            if (off > 0.35f * h.r && way > 1) h.dx = wayX / way, h.dy = wayY / way;
            h.from = std::max(begins, to - 150.f), h.to = to;
        } else { later(c, 0.12, [=] { furrow(p, h, n + 1); }); return; }
    } else if (way > 0.3f * c.length) {
        if (first || off > 0.35f * h.r) h.dx = wayX / way, h.dy = wayY / way, along = way;
        h.to = along + std::max(0.5f * c.length * std::fabs(fw.x * h.dx + fw.y * h.dy), 0.8f * h.r) - 0.6f * h.r;
        h.from = std::max(begins, h.to - 150.f);
    } else {  // the belly, from its middle on
        const float l = std::max(0.f, 0.5f * c.length * flat - 0.6f * h.r);
        h.x = mid.x, h.y = mid.y, h.from = -l, h.to = l;
        if (flat > 0.1f) h.dx = fw.x / flat, h.dy = fw.y / flat;
    }
    // how the ground lies there
    bool wet = false, wet2 = false;
    const auto under = [&](Vector3 q, bool* w2) {  // (a part that has come off lies there: as high as where it hit)
        const float z = ground(q, w2, c.v);
        return (g_under.a || g_under.b) && ENTITY::DOES_ENTITY_EXIST(g_under) ? c.at.z : z;
    };
    const float top = std::max(mid.z, c.at.z + 8.f), a = under(V(h.x + h.dx * h.from, h.y + h.dy * h.from, top), &wet), b = under(V(h.x + h.dx * h.to, h.y + h.dy * h.to, top), &wet2);
    // On a bridge, or a roof: it doesn't lie on the ground below.
    const float up = mid.z - ground(mid, nullptr, c.v);
    if (still && up > 0.12f * c.length + 2.5f) { logf("furrow: it lies %.1f m above the ground, none", up); return; }
    if (wet || wet2 || std::fabs(a - c.at.z) > 12.f || std::fabs(b - c.at.z) > 12.f) {
        logf("furrow: no ground for it (%.1f and %.1f, it hit at %.1f%s)", a, b, c.at.z, wet || wet2 ? ", water" : "");
        if (!still) later(c, 0.3, [=] { furrow(p, h, n + 1); });
        return;
    }
    h.rise = h.to > h.from ? (b - a) / (h.to - h.from) : 0, h.z = a - h.rise * h.from, h.solid = still;
    // Only the airport's level ground gives way (the user's wish): elsewhere slopes, kerbs and buildings would be bent as well, and stand about as black sheets.
    const auto place = [&](float u, float w) { return V(h.x + h.dx * u - h.dy * w, h.y + h.dy * u + h.dx * w, h.z + h.rise * u); };
    bool field = std::fabs(h.rise) < 0.04f;
    for (float u = h.from; u <= h.to + 1; u += std::max(20.f, 0.5f * (h.to - h.from))) field &= onField(place(u, 0));
    int looks = 0, uneven = 0, built = 0;
    if (field) for (float u = h.from - h.r - 3.f; u <= h.to + h.r + 3.f; u += 4.f) for (float w : {-h.r - 2.f, 0.f, h.r + 2.f}) {
        const Vector3 q = place(u, w);
        const float z = ground(V(q.x, q.y, q.z + 40.f), nullptr, c.v, true) - q.z;
        const bool thing = (g_under.a || g_under.b) && ENTITY::DOES_ENTITY_EXIST(g_under);  // a part that has come off, a car: not how the ground is
        ++looks, built += !thing && z > 2.f && z < 60.f, uneven += !thing && std::fabs(z) > 0.7f;
#ifdef LAB
        if (std::fabs(z) > 0.7f) { const Entity w2 = g_under; const bool is = (w2.a || w2.b) && ENTITY::DOES_ENTITY_EXIST(w2); logf("furrow: uneven at %.1f %.1f: %.2f, on %llX %llX %s model %016llX", q.x, q.y, z, (unsigned long long)w2.a, (unsigned long long)w2.b, is ? "a thing" : "the map", is ? (unsigned long long)modelOf(w2) : 0ull); }
#endif
    }
    if (!field || built > 1 || uneven > 1 + looks / 10) { logf("furrow: %s (%d of %d looks uneven, %d built on): the ground stays as it is", field ? "not level" : "not on the airport's field", uneven, looks, built); return; }
    if (first || still) logf("furrow: %.0f m long, it %s %.0f m, %.1f s after it came down", h.to - h.from + 1.2f * h.r, still ? "slid" : "has slid", way, now() - c.t0);
    wreck::g_dug = [](const wreck::Hollow& q) { blackPit(q), sink(q); };
    std::vector<wreck::Hollow> all{h};
    if (still) for (const Vector3& e : enginesOf(c)) {  // the engines lie in the ground as well
        const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, e);
        const float level = h.z + h.rise * ((q.x - h.x) * h.dx + (q.y - h.y) * h.dy), z = ground(V(q.x, q.y, std::max(q.z, level + 1.f)), nullptr, c.v, true), R2 = c.length > 60 ? 2.5f : 2.2f;
        if (std::fabs(z - level) > 2.5f || q.z - z > 0.17f * c.length) { logf("furrow: an engine %.1f m up, the ground there %.1f from level: none", q.z - z, z - level); continue; }  // that wing stands up
        wreck::Hollow k;
        k.id = h.id * 8 + 100000 + int(all.size()), k.x = q.x, k.y = q.y, k.z = z, k.r = R2, k.deep = 0.75f, k.seed = h.seed + 7.f * float(all.size());
        if (way > 4) k.dx = wayX / way, k.dy = wayY / way; else if (flat > 0.1f) k.dx = fw.x / flat, k.dy = fw.y / flat;
        k.from = -2.4f - std::min(0.4f * way, 9.f), k.to = 2.4f, k.solid = true;  // a groove behind it, the way it came
        all.push_back(k);
    }
    if (still) logf("furrow: %zu engines lie in the ground", all.size() - 1);
    wreck::dig(all);
    if (!still) later(c, 0.12, [=] { furrow(p, h, n + 1); });
}
void slowFire(Crash* p, int tries);
float g_tune[4] = {-0.1f, 0.42f, 0.115f, 0.3f}, g_tuneBlast = 0.42f, g_tuneIn[4] = {1.15f, 0.48f, 0.58f, 2.0f};  // a burst; the fire in the cabin: size, how low, how far to the side, the smoke
float g_smokeUp = 0.97f;
std::string g_smokeName = "ent_amb_smoke_factory_stack_thick_sm", g_inName = "ent_amb_fire_int_fireplace";  // the flames of an engine fire: tried out in the game
std::vector<Entity> g_calls;  // wrecks the fire brigade is called to
void belly(const Entity& v);
// It has met the ground: everything that happens from then on.
void onGround(Crash& c) {
    c.grounded = true;
    for (int h : c.trail) fx::stop(h, false);
    c.trail.clear();
    Crash* p = &c;
    const float s = c.s, S = 6.5f * s;  // S: an effect's scale for a 6 m explosion of the game's
    const float B = S * g_blast;  // the fireballs: smaller, at full size they hid the whole airport
    const float run = std::clamp(c.speed * 0.9f, 0.f, 110.f) * std::max(0.35f, s);  // how far the fuel runs on
    const Vector3 side = V(-c.dir.y, c.dir.x, 0);
    c.fell = !c.slow && (c.air || c.speed > 15.f), c.hitAt = c.at;
    c.at.z = ground(c.at, &c.wet, c.v);
    c.lightUntil = now() + 1.6;
    if (givesWay(c)) {
        static int ids = 0;
        wreck::Hollow h;
        h.id = ++ids, h.x = c.hitAt.x, h.y = c.hitAt.y, h.r = std::clamp(0.09f * c.length, 1.8f, 6.6f), h.deep = 0.95f, h.seed = rnd(1.f, 90.f), h.dx = c.dir.x, h.dy = c.dir.y;
        wreck::scout(12);
        later(c, 0.02, [=] { furrow(p, h, 0); });
    }
    if (givesWay(c)) later(c, 0.25, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        wheelsOff(p->v), belly(p->v);
        Loose l;
        l.of = p->v, l.model = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, p->v), l.reach = 0.75f * std::max(p->length, p->span), l.next = now() + 0.6;
        g_loose.push_back(l);
    });
    if (!c.wet) c.ground = c.at.z;
    logf("on the ground at %.1f %.1f %.1f%s: size %.2f, %.0f km/h, fuel runs %.0f m", c.at.x, c.at.y, c.at.z, c.wet ? " (water)" : "", s, c.speed * 3.6f, run);
    const auto spot = [p](float along, float off, float up) {
        const Vector3 side2 = V(-p->dir.y, p->dir.x, 0);
        Vector3 q = p->at + p->dir * along + side2 * off;
        q.z = std::max(p->at.z - 25.f, ground(q, nullptr, p->v)) + up;
        return q;
    };
    if (c.plain) {
        later(c, 0.6, [=] { cockpitBurns(*p, 60 * g_set.burnMinutes); });
        return;
    }
    // the hit: flash, dust, the first ball
    bang(c.at + V(0, 0, 1), c.blast, 1.f, false);
    if (c.wet) fx::once("exp_water", c.at, S * 1.4f);
    else fx::once("exp_grd_rpg_dirt", c.at, B * 0.5f);
    fx::once("exp_grd_veh_heli", c.at, B * 1.25f);
    fx::once("exp_grd_petrol_pump", c.at + V(0, 0, 1), B);
    shake(c.at, std::max(0.4f, s));
    // (Measured alone, 43 frames a second without: exp_grd_veh_boat at this size 26, exp_grd_rpg_dirt at twice this size 32, the others 40 to 43. Together they made 8.)
    // the fuel: it goes on the way the aircraft went, wide as its wings, getting smaller
    const int n = std::clamp(int(run / (13.f * std::max(0.4f, s))), 2, 8);
    for (int i = 1; i <= n; ++i) {
        const float k = float(i) / float(n), off = (i & 1 ? 1.f : -1.f) * c.span * rnd(0.1f, 0.36f);
        later(c, 0.05 + 0.75 * k, [=] {
            const Vector3 q = spot(run * k, off, 0.5f);
            fx::once(i % 3 == 0 ? "exp_grd_petrol_pump" : "exp_grd_veh_car", q, B * (1.15f - 0.45f * k));
            if (i % 2 == 0) bang(q, p->blast, 0.7f, false);
        });
    }
    // the cloud that rises from it, a moment after
    for (int i = g_cut & 4 ? 4 : 0; i < 4; ++i)
        later(c, 0.45 + 0.38 * i, [=] {
            Vector3 q = spot(run * 0.3f + rnd(-6.f, 6.f) * s, rnd(-6.f, 6.f) * s, 0);
            q.z += (14.f + 15.f * i) * s * g_blast;
            fx::once("exp_grd_veh_car", q, B * (1.25f - 0.08f * i));
        });
    // tanks and engines that go later
    const int more = g_cut & 2 ? 0 : s > 0.6f ? 6 : s > 0.25f ? 3 : 1;
    for (int i = 0; i < more; ++i)
        later(c, 2.2 + i * rnd(1.4f, 3.2f), [=] {
            const Vector3 q = spot(rnd(-0.2f, 1.f) * run, rnd(-0.4f, 0.4f) * p->span, 1.f);
            fx::once(i % 3 == 1 ? "exp_grd_petrol_pump" : "exp_grd_veh_car", q, B * rnd(0.45f, 0.85f));
            bang(q, p->blast, 0.5f, false);
            shake(q, 0.35f * s);
        });
    if (c.roof && !c.slow) {  // one that comes down: both openings at once, as soon as its new hull is made, while it may still slide
        c.slow = true;
        wreck::keepBack(c.v);
        breakUp(c.v, c.span, c.length, c.front, c.back, c.bottom, c.heli, rnd(1.f, 90.f));
        later(c, 0.1, [=] { roofBursts(p, 2, 0); });
    }
    later(c, 0.45, [=] { breakWhenStill(p, 60 * g_set.burnMinutes); });
    if (c.wet) {  // on water: burning fuel for a while, no fires on the ground
        later(c, 0.8, [=] { burn(*p, "ent_amb_fire_refinery_stack", spot(4, 0, 0.5f), S * 1.1f, 60 * g_set.burnMinutes * 0.4, true); });
        return;
    }
    if (g_set.brigade && !c.heli && c.length > 9.f) later(c, 0.8, [=] { if (ENTITY::DOES_ENTITY_EXIST(p->v)) g_calls.push_back(p->v); });
    // what stays: the column of black smoke, smaller fires along the way, embers
    const double burnFor = 60 * g_set.burnMinutes;
    if (c.roof) for (int i = 0; i < 2; ++i) later(c, 0.35 + 0.3 * i, [=] {  // it burns at the roots of its wings from the first moment on, on the aircraft itself, not on the grass beside it
        blaze(*p, V((i ? -0.09f : 0.09f) * p->span, 0.02f * p->length, 0.f), S * (i ? 0.6f : 0.75f), burnFor);
    });
    if (!c.roof) later(c, 0.7, [=] { burn(*p, "ent_amb_fire_refinery_stack", spot(run * 0.25f, 0, 0.5f), S * (p->roof ? 0.8f : 2.1f), burnFor, true); });
    if (!c.roof) later(c, 1.1, [=] { burn(*p, "ent_amb_fire_refinery_stack", spot(run * 0.7f, p->span * 0.15f, 0.5f), S * (p->roof ? 0.7f : 1.4f), burnFor * 0.8, true); });
    if (s > 0.5f && !c.roof) later(c, 1.5, [=] { burn(*p, "ent_amb_fire_refinery_stack", spot(-4.f, -p->span * 0.2f, 0.5f), S * 1.1f, burnFor * 0.6, true); });
    if (!c.roof) later(c, 0.9, [=] { burnOn(*p, "ent_amb_fire_refinery_stack", V(0, p->length * 0.06f, 1.f), S * 1.2f, burnFor); });
    if (s > 0.4f && !c.roof) later(c, 1.7, [=] { burnOn(*p, "ent_amb_fire_refinery_stack", V(0, p->length * -0.24f, 1.f), S * 0.8f, burnFor * 0.7); });
    if (p->length > 9.f) {  // sheet metal and pipes; from an airliner luggage too
        const int bags = p->length > 28.f ? int(14 * g_throwShare) : 0, scrap = std::clamp(int(p->length * 0.16f * g_throwShare), 2, 10);
        for (int i = 0; i < bags + scrap; ++i)
            later(c, 0.35 + 0.07 * i, [=] {
                const uint64_t key = i < bags ? kLuggage[size_t(i) % std::size(kLuggage)] : kScrap[size_t(i) % std::size(kScrap)];
                const Vector3 side2 = V(-p->dir.y, p->dir.x, 0);
                throwOne(*p, key, spot(rnd(0.f, 0.9f) * run, rnd(-0.25f, 0.25f) * p->span, rnd(2.f, 6.f)), p->dir * rnd(4.f, 26.f) + side2 * rnd(-13.f, 13.f) + V(0, 0, rnd(5.f, 14.f)));
            });
    }
    // parts thrown far out of it, burning: they burn on out there by themselves
    const int parts = std::max(3, int((s > 0.5f ? 9 : s > 0.25f ? 5 : 3) * g_throwShare));
    for (int i = 0; i < parts; ++i)
        later(c, 0.2 + 0.09 * i, [=] {
            const float a = 6.2832f * (float(i) + rnd(-0.3f, 0.3f)) / float(parts), v = rnd(13.f, 24.f) * std::max(0.55f, std::sqrt(s));
            const Vector3 way = V(std::cos(a), std::sin(a), 0);
            throwOne(*p, kScrap[size_t(i) % std::size(kScrap)], spot(way.x * p->dir.x * 6 + way.y * p->dir.y * 6, 0, 5.f * std::max(0.5f, s)) + way * (6.f * s), way * v + p->dir * (0.25f * p->speed) + V(0, 0, rnd(9.f, 17.f)), (p->roof ? rnd(0.9f, 1.5f) : rnd(1.3f, 2.6f)) * std::max(0.6f, s));
        });
    const int fires = g_cut & 16 ? 0 : std::clamp(int(9 * s), 3, 9);
    for (int i = 0; i < fires; ++i)
        later(c, 0.5 + 0.12 * i, [=] {
            const Vector3 q = spot(rnd(-0.15f, 1.25f) * run, rnd(-0.5f, 0.5f) * p->span, 0.1f);
            if (p->roof) {  // Every fire out there has something that burns under it, a bag or a piece of the hull, and is no larger than that (the user's wish: large ones stood on bare grass).
                const uint64_t key = i % 3 == 0 || p->length < 28.f ? kScrap[size_t(i) % std::size(kScrap)] : kLuggage[size_t(i) % std::size(kLuggage)];
                throwOne(*p, key, q + V(0, 0, 0.8f), V(rnd(-1.5f, 1.5f), rnd(-1.5f, 1.5f), 0.5f), rnd(0.8f, 1.3f));
                return;
            }
            if (i % 3 == 1 && (i == 1 || !p->roof)) burn(*p, "ent_amb_fire_refinery_stack", q, rnd(1.6f, 3.2f) * std::max(0.5f, s), burnFor * rnd(0.3f, 0.8f), true);  // small smoky ones
            else burn(*p, i % 3 ? "ent_amb_kit_amo_sugar_cane_field_fire" : "ent_amb_fire_landfill", q, rnd(3.f, 5.f) * std::max(0.4f, s), burnFor * rnd(0.35f, 1.f));
            if (i % 3 == 0) FIRE::START_SCRIPT_FIRE(q, 25.f, Any(0), 1.0f, 0);
        });
}

// ---- The aircraft the game has ----
bool yes(uint64_t native, uint64_t model) { return (vh::invoke<uint64_t>(native, model) & 0xFF) != 0; }
// The game's own time, in seconds: what moves goes on by this, not by the clock (between two of our turns that differs by a sixth in 0.8.1 and by much more in the native 0.9.1).
double g_played = 0;
void playOn() {
    static int was = MISC::GET_GAME_TIMER();
    const int is = MISC::GET_GAME_TIMER(), ms = is - was;
    was = is;
    if (ms <= 0) return;
    const float f = MISC::GET_FRAME_TIME() * 1000.f;  // finer than the timer; when turns were missed the timer has it all
    g_played += (std::fabs(f - float(ms)) < 1.6f ? double(f) : double(std::min(ms, 5000))) / 1000;
}
struct Moment { double t; Vector3 v; float says = 0; };
constexpr uint64_t kFighter = 0x6C0088BE0B1440A1ull;  // the P-996: it blows up the game's own way, without openings (the user's wish); just the ground shows it, and its cockpit burns
// A fall of our own, frame by frame: one push was lost at once. Where even that doesn't move it, it's carried down.
#ifdef LAB
bool g_airHold = false;  // tests: held fast, as the traffic's was: only carrying helps
#endif
struct Fall {
    Vector3 v{}, last{};
    double since = 0;
    float high = 0, want = 0;
    int stuck = 0;
    bool hand = false, begun = false;
    void step(const Entity& e, float dt, double t, float length) {
        v = V(v.x * (1 - 0.08f * dt), v.y * (1 - 0.08f * dt), std::max(v.z - 9.8f * dt, -80.f));
        const Vector3 p = pos(e);
        // Is it coming down as it should? Only that counts: the game may go on drawing it along its way to the runway, level.
        if (!hand) {
            if (!begun) since = t, high = p.z, want = 0;
            want -= v.z * dt;
            if (t - since > 0.25) {
                stuck = high - p.z < 0.35f * want ? stuck + 1 : 0;
                if (stuck > 0) hand = true, logf("in the air: nothing moves it, carried down (%.1f m of %.1f; %d %d)", high - p.z, want, int(ENTITY::IS_ENTITY_WAITING_FOR_WORLD_COLLISION(e) & 0xFF), int(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) & 0xFF));
                since = t, high = p.z, want = 0;
            }
        }
        if (p.z < 60 && !(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) & 0xFF)) STREAMING::REQUEST_COLLISION_AT_COORD(V(p.x, p.y, 4.f));
        if (hand) {
            const Vector3 from = begun && len(last - p) < 20 ? last : p, to0 = from + v * dt, to = V(to0.x, to0.y, std::max(to0.z, std::min(from.z, ground(from, nullptr, e) + 0.065f * length)));  // onto its belly, no lower; from where it was put, not from where the game has it
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, to, FALSE, FALSE, FALSE, -1.f), last = to;
        } else last = p;
        ENTITY::SET_ENTITY_VELOCITY(e, v), begun = true;
#ifdef LAB
        if (g_airHold) ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
#endif
    }
};
struct Craft { Vector3 flew{}; Fall fall; double flewAt = -99, fallAt = 0; double early = 0, earlyLook = 0; int had2 = 0; bool plain = false; double freed = -99, traced = 0, going = 0; float cruise = 0; Vector3 way{}, here{}; float glide = 0, climb = 0; Vector3 tilt{}; size_t offWas = 0; bool over = false; bool yours = false; double bumped = 0, tell = 0, yieldLook = 0, clearAt = 0; float stopIn = 1e9f; bool yields = false, frozen = false, told = false; bool smoulder = false; float hp = 1000, had = 1000; Entity v{}; Vector3 p{}, vel{}; std::vector<Moment> past; double at = 0, played = 0, next = 0; float length = 20, span = 20, front = 10, back = -10, bottom = -2; bool alive = true, heli = false, burning = false; double seen = 0; int n = 0; std::vector<int> off; std::vector<Ours> hits; double safe = 0, gone = 0; float said = 0; double deaf = 0; bool set = false, burnt = false; };
std::vector<Craft> g_craft;
void sweep(Crash& c) {  // what flew out of it, away at once: with one crash after another in the same place it would pile up
    for (Entity& o : c.things) if (ENTITY::DOES_ENTITY_EXIST(o)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&o));
    c.things.clear();
}
void letGo(Crash& c) {  // the game may clear it all away once you're gone
    for (auto& l : c.loops) fx::stop(l.h, false);
    for (int h : c.trail) fx::stop(h, false);
    for (Entity& o : c.things) if (ENTITY::DOES_ENTITY_EXIST(o)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&o));
    if (ENTITY::DOES_ENTITY_EXIST(c.v) && !wreck::holds(c.v)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&c.v));  // the bent wreck lets it go itself
}
// A wreck weighs hundreds of tons: no blast lifts it or shoves it about (the game's do, and ours all the more: an airliner that lay on the runway went up 3 m), and it comes down hard.
// Hanging in the air: the game carries its traffic along by itself and lets go of it once it's hit, and what nobody flies then stays where it is, 50 m up (it counted as lying there).
bool aloft(const Entity& v, float length) {
    if (!g_airFix) return false;  // well above the ground, and the ground is known
    const Vector3 p = pos(v);
    const float up = p.z - ground(p, nullptr, v);
    return up > 8.f + 0.3f * length && up < 400.f;
}
void letFall(const Entity& v, Vector3 how) {
    VEHICLE::SET_DISABLE_SUPERDUMMY(v, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE), ENTITY::SET_ENTITY_DYNAMIC(v, TRUE), ENTITY::SET_ENTITY_HAS_GRAVITY(v, TRUE), PHYSICS::ACTIVATE_PHYSICS(v), ENTITY::SET_ENTITY_VELOCITY(v, how);
}
struct Heavy { bool drop = false; double dropLook = 0; Fall fall; bool part = false, close = false; double looked = 0; Entity v{}; Vector3 was{}; double at = 0, played = 0, until = 0; int held = 0; float length = 0; double still = 0, lay = 0; Vector3 fore{}, right{}; bool fixed = false; float roll = 9, pitch = 9, yaw = 0; int held2 = 0; bool down = false; double downAt = 0; float low = 0; };
std::vector<Heavy> g_heavy;
float g_weight = 1;  // tests: 0 as the game has it
void weigh(Entity v, float length, bool part) {
    for (size_t i = 0; i < g_heavy.size(); ++i) if (same(g_heavy[i].v, v)) { g_heavy.erase(g_heavy.begin() + ptrdiff_t(i)); break; }
    Heavy h;
    h.v = v, h.length = length, h.part = part;
    g_heavy.push_back(h);
}
// Down it goes, whatever the game does with it: one push alone was lost at once, and the game carried it on along its way to the runway, 60 m up.
void dropIt(const Entity& v, Vector3 how, bool hand) { for (Heavy& h : g_heavy) if (same(h.v, v)) h.drop = true, h.fall = Fall{}, h.fall.v = how, h.fall.hand = hand; }
bool weighed(const Entity& v) { for (const Heavy& h : g_heavy) if (same(h.v, v)) return true; return false; }
// Without its wheels it comes down on its belly: the aircraft's own shape would stop at the engines, so at rest it's let down, and level, until the belly lies on the ground (or in the furrow).
// A small jet's wings sit as low as its belly: let down into the furrow, which is only as wide as the hull, they went into the ground beside it. How far they are above it.
float wingsLeft(const Heavy& h) {
    float least = 1e9f;
    for (int k = 0; k < 2; ++k) {
        const int a = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(h.v, int(joaat(k ? "wing_r" : "wing_l"))), b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(h.v, int(joaat(k ? "aileron_r" : "aileron_l")));
        const uint64_t o = objectOf(h.v);
        if (a <= 0 || b <= 0 || !o || !partOn(o, a)) continue;  // that wing is gone
        const Vector3 root = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(h.v, a), tip = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(h.v, b);
        for (float f : {0.3f, 0.6f, 0.95f}) {
            const Vector3 q = root + (tip - root) * f;
            const float g = ground(V(q.x, q.y, q.z + 2.f), nullptr, h.v);
            if (g > q.z - 50) least = std::fmin(least, q.z - g - 0.006f * h.length);
        }
    }
    return least;
}
void letDown(Heavy& h, double t) {
    const float dt = std::clamp(float(g_played - h.played), 0.001f, 0.1f);
    h.at = t, h.played = g_played;
    if (h.downAt == 0) h.downAt = t;
    const wreck::Shape* s = wreck::planOf(h.v);
    if (!s) { if (t - h.downAt > 20) h.down = false; return; }
    const float belly = s->zc - s->r, y = 0.2f * h.length;
    const Vector3 here = pos(h.v);
    const auto gap = [&](float at) { const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(0, at, belly)); return q.z - ground(V(q.x, q.y, q.z + 1.5f), nullptr, h.v); };
    ground(here, nullptr, h.v);
    if (g_guess) { h.downAt = t; return; }  // not before the ground is loaded
    const float a = gap(y), b = gap(-y), wing = h.length < 30 ? wingsLeft(h) : 1e9f, by = std::clamp(std::min((a + b) / 2, wing), 0.f, 1.1f * dt), tilt = std::clamp((a - b) / (2 * y), -0.05f * dt, 0.05f * dt);
    if (a > 100 || b > 100) { if (t - h.downAt > 25) h.down = false; return; }  // no ray found the ground just now
    const Vector3 over = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(0, 0, 10)) - here;
    if (over.z < 9.6f) { h.down = false; logf("weight: it lies askew (%.1f), not let down", over.z); return; }  // on a wing: it sank 3.4 m into the ground
    if (t - h.downAt > 25 || a + b > 12 || a + b < -4) { h.down = false; logf("weight: let down %.1f m, %.1f and %.1f left", h.low, a, b); return; }
    if (wing < 0.02f) { h.down = false; logf("weight: let down %.2f m, its wings lie on the ground (%.2f), %.1f and %.1f left", h.low, wing, a, b); return; }
    if (by < 0.02f && std::fabs(a - b) < 0.15f) return;
    h.low += by;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.v, V(here.x, here.y, here.z - by), TRUE, TRUE, FALSE, -1.f);
    const Vector3 e = ENTITY::GET_ENTITY_ROTATION(h.v, 2);
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(h.v);
    const float unit = std::fabs(std::remainder(e.z - std::atan2(-f.x, f.y), 6.2831853f)) < 0.02f ? 1.f : 57.29578f;
    if (std::fabs(a - b) > 0.1f) ENTITY::SET_ENTITY_ROTATION(h.v, V(e.x - tilt * unit, e.y, e.z), 2, FALSE);
}
#ifdef LAB
struct Spin { Entity v{}; Vector3 f{}, r{}, w{}; int flips = 0, frames = 0; };
std::vector<Spin> g_spins;  // how often a loose part in the air suddenly turns the other way
bool g_old = false;         // as it was before
void watchSpin(const Heavy& h, float dt) {
    Spin* s = nullptr;
    for (Spin& q : g_spins) if (same(q.v, h.v)) s = &q;
    if (!s) g_spins.push_back({h.v}), s = &g_spins.back();
    const Vector3 p = pos(h.v), f = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(0, 1, 0)) - p, r = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(1, 0, 0)) - p;
    const auto x = [](Vector3 a, Vector3 b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); };
    const Vector3 w = (x(s->f, f) + x(s->r, r)) * (1 / dt);
    if (s->frames++ > 1 && !h.close && w.x * s->w.x + w.y * s->w.y + w.z * s->w.z < 0 && len(w) > 0.25f && len(s->w) > 0.25f && ++s->flips % 8 == 1) logf("flip: %llX, %d, %.1f s old, %.1f m up, %.1f %.1f %.1f, speed %.2f, turns %.1f and %.1f, touches %d, %.0f m from the hull", (unsigned long long)h.v.b, s->flips, float(s->frames) * dt, p.z - ground(p), p.x, p.y, p.z, len(h.was), len(w), len(s->w), int(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(h.v) & 0xFF), g_crashes.empty() ? 0.f : len(g_crashes.back().at - p));
    s->f = f, s->r = r, s->w = w;
}
#endif
void heavy() {
    const double t = now();
    for (size_t i = 0; i < g_heavy.size();) {
        Heavy& h = g_heavy[i];
        if (!ENTITY::DOES_ENTITY_EXIST(h.v)) { g_heavy.erase(g_heavy.begin() + ptrdiff_t(i)); continue; }
        ++i;
        if (h.fixed) { if (h.down) letDown(h, t); continue; }
        const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, h.v, FALSE);
        const float dt = std::clamp(float(g_played - h.played), 0.001f, 0.1f);
        const bool first = h.at == 0;
        h.at = t, h.played = g_played;
        if (h.part && t - h.looked > 0.12) h.looked = t, h.close = pos(h.v).z - ground(pos(h.v)) < 2.5f;
#ifdef LAB
        if (h.part && !first) watchSpin(h, dt);
        const bool part = h.part && !g_old;
#else
        const bool part = h.part;
#endif
        if (h.drop) {
            if (t > h.dropLook) {
                h.dropLook = t + 0.08;
                const Vector3 p = pos(h.v);
                const float up = p.z - ground(p, nullptr, h.v);
                if (up < (h.fall.hand ? 0.3f + 0.065f * h.length : 3.f + 0.12f * h.length) || p.z < -60 || ((ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(h.v) & 0xFF) && !h.fall.hand && std::fabs(v.z) < 0.3f * std::fabs(h.fall.v.z) && h.fall.v.z < -8)) h.drop = false, h.was = h.fall.v;  // there: the ground does the rest
            }
            if (h.drop) { h.fall.step(h.v, dt, t, h.length), h.was = h.fall.v, h.lay = h.still = 0; continue; }
        }
        if (first || g_weight == 0) { h.was = v; continue; }
        if (part && !h.close) {  // a loose part in the air flies and tumbles as it likes: whatever is set on it there makes it twitch; only the kick of a blast is cut down, once
            Vector3 to = v;
            if (v.z - h.was.z > 2.f) to.z = std::max(h.was.z, 2.f);
            const float a = std::hypot(v.x, v.y), most = std::hypot(h.was.x, h.was.y) + 3.f;
            if (a > most) to.x *= most / a, to.y *= most / a;
            if (len(to - v) > 0.5f) ENTITY::SET_ENTITY_VELOCITY(h.v, to), ++h.held;
            h.was = to, h.lay = h.still = 0, h.roll = h.pitch = 9;
            continue;
        }
        Vector3 to = v;
        const bool lies = (ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(h.v) & 0xFF) != 0;
        if (!lies && v.z < -1.5f) to.z = std::max(std::min(v.z, h.was.z) - 5.f * g_weight * dt, -75.f);  // falls half as fast again
        else if (v.z > 0.1f && v.z > h.was.z) to.z = std::min(v.z, std::max(0.f, h.was.z));
        const float a = std::hypot(v.x, v.y), b = std::hypot(h.was.x, h.was.y), most = b + 1.5f * dt;
        if (a > most && a > 0.1f) to.x *= most / a, to.y *= most / a;
        if (len(to - v) > 0.02f) ENTITY::SET_ENTITY_VELOCITY(h.v, to), ++h.held;
        h.was = to;
        // It doesn't rock either (each small blast after the first set it swaying, like a tin can), and once it has come to rest nothing moves it any more.
        if (!lies && len(v) > 1.f) { h.lay = h.still = 0; continue; }
        if (h.lay == 0) h.lay = t;
        const Vector3 here = pos(h.v), f = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(0, 10, 0)) - here, q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(10, 0, 0)) - here;
        const float turn = std::max(len(f - h.fore), len(q - h.right)) / 10 / dt;  // how fast it turns (setting that does nothing in this game)
        h.fore = f, h.right = q;
        // Nor does it roll about: lying there it can only settle. What it leans over gets less, never more, and it hardly spins.
        if (g_weight != 0 && h.length > 9 && (!part || (t - h.lay > 0.4 && len(v) < 3.f))) {
            constexpr float kDeg = 57.29578f;
            const Vector3 up = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(h.v, V(0, 0, 10)) - here;
            const float pitch = std::asin(std::clamp(f.z / 10, -1.f, 1.f)) * kDeg, roll = std::atan2(-q.z, up.z) * kDeg, yaw = std::atan2(-f.x, f.y) * kDeg;
            if (std::fabs(pitch) < 70) {
                if (h.roll > 8.9f && h.roll < 9.1f) h.roll = std::max(5.f, std::fabs(roll)), h.pitch = std::max(8.f, std::fabs(pitch)), h.yaw = yaw;
                const float r2 = std::clamp(roll, -h.roll, h.roll), p2 = std::clamp(pitch, -h.pitch, h.pitch), turned = std::remainder(yaw - h.yaw, 360.f), y2 = h.yaw + std::clamp(turned, -20.f * dt, 20.f * dt);
                h.roll = std::max(5.f, std::min(h.roll, std::fabs(r2) + 0.5f)), h.pitch = std::max(8.f, std::min(h.pitch, std::fabs(p2) + 0.5f)), h.yaw = y2;
                if (std::fabs(r2 - roll) > 0.05f || std::fabs(p2 - pitch) > 0.05f || std::fabs(std::remainder(y2 - yaw, 360.f)) > 0.05f) {
                    static int unit = 0;  // whether the game counts turns in degrees or not: from what it says itself
                    if (!unit) { const Vector3 e = ENTITY::GET_ENTITY_ROTATION(h.v, 2); const float big = std::fabs(yaw) > 8 ? yaw : 0, z = e.z; if (big != 0) unit = std::fabs(std::remainder(z - big, 360.f)) < 3 ? 1 : 2, logf("weight: turns are counted in %s", unit == 1 ? "degrees" : "radians"); }
                    if (unit) {
                        const float k = unit == 1 ? 1.f : 1 / kDeg;
                        ENTITY::SET_ENTITY_ROTATION(h.v, V(p2 * k, r2 * k, y2 * k), 2, FALSE), ENTITY::SET_ENTITY_VELOCITY(h.v, to), ++h.held2;
                    }
                }
            }
            const float along = std::hypot(to.x, to.y);
            if (along > 0.3f) { const float less = std::max(0.f, 1 - 5.f * dt / along); to.x *= less, to.y *= less; ENTITY::SET_ENTITY_VELOCITY(h.v, to), h.was = to; }  // it scrapes to a stop
        }
        if (len(to) > 0.35f || turn > 0.03f) h.still = t;
        if (h.length > 14 && t - h.lay > 1.5 && (t - h.still > 0.5 || (t - h.lay > 5 && len(to) < 1.2f && turn < 0.2f))) {
            if (aloft(h.v, h.length)) { h.lay = h.still = 0, h.was = V(0, 0, -6), letFall(h.v, h.was); continue; }
            ENTITY::FREEZE_ENTITY_POSITION(h.v, TRUE), h.fixed = true;
            logf("weight: at rest after %.1f s, held level %d times", t - h.lay, h.held2);
        }
    }
}
void belly(const Entity& v) { for (Heavy& h : g_heavy) if (same(h.v, v)) h.down = true; }
void sink(const wreck::Hollow& p) {  // what lay there already is let go once more, and comes to rest in it
    for (Heavy& h : g_heavy) {
        if (!ENTITY::DOES_ENTITY_EXIST(h.v)) continue;
        const Vector3 q = pos(h.v);
        const float l = p.along(q.x, q.y);
        if (std::hypot(q.x - p.x - p.dx * l, q.y - p.y - p.dy * l) > 1.7f * p.r + 0.25f * h.length) continue;
        if (h.down && h.length > 14) { h.downAt = 0; continue; }  // that one is let down into it
        if (h.fixed) ENTITY::FREEZE_ENTITY_POSITION(h.v, FALSE);
        h.fixed = false, h.at = h.lay = h.still = 0;
        ENTITY::SET_ENTITY_VELOCITY(h.v, V(0, 0, -0.5f));  // awake
    }
}
// whole: it burns out where it is, with its wings and its tail still on (the game's own explosion always takes off everything that can come off)
void cabinDies(const Entity& v);
void killInside(const Entity& v) {
    cabinDies(v);
    for (int i = -1; i < 16; ++i) {
        const Entity who = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, i);
        if ((who.a || who.b) && !same(who, me()) && ENTITY::DOES_ENTITY_EXIST(who)) ENTITY::SET_ENTITY_HEALTH(who, 0, Entity{}, FALSE, FALSE);
    }
}
// Hit in the middle on the ground, an airliner doesn't blow up at once: where it was hit the roof burns through, and the cockpit burns; then the other opening; then it goes.
bool brigadeComes(Vector3 at);
void blowUp(Crash* p) {
    p->slow = true;
    for (Craft& f : g_craft) if (same(f.v, p->v)) f.alive = false, f.burnt = true, f.burning = false;
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    p->at = pos(p->v), p->speed = 0;
    killInside(p->v);
    logf("slow fire: it blows up, %.1f s after the hit", now() - p->t0);
    onGround(*p);
}
void otherOpening(Crash* p, int tries = 0) {
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    const int k = wreck::openNext(p->v);
    if (k == 0 && tries < 100) { later(*p, 0.15, [=] { otherOpening(p, tries + 1); }); return; }
    logf("slow fire: the other opening %s, %.1f s after the hit", k > 0 ? "is there" : "didn't open", now() - p->t0);
    if (k > 0) g_unscorched.push_back({p->v, now() + 5, 5, p->otherAt});
}
// The roof has burnt through: that comes some seconds after the flames, as the new hull takes that long to make.
void firstOpening(Crash* p, int tries = 0) {
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    if (!wreck::shapeOf(p->v)) { if (tries < 80) later(*p, 0.15, [=] { firstOpening(p, tries + 1); }); return; }
    logf("slow fire: the first opening is there, %.1f s after the hit", now() - p->t0);
    g_unscorched.push_back({p->v, now() + 5});
}
void slowFire(Crash* p, int tries) {  // first the flames, then the opening they come out of; both times
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    const wreck::Shape* s = wreck::planOf(p->v);
    if (!s) {
        if (tries < 120) later(*p, 0.1, [=] { slowFire(p, tries + 1); }); else if (cockpitBurns(*p, 60 * g_set.burnMinutes); !p->low) blowUp(p); else p->roofAt = now();
        return;
    }
    p->firstAt = s->open[0].y;
    for (const wreck::Opening& o : s->next) if (std::fabs(o.y - p->firstAt) > 0.1f) p->otherAt = o.y;
    logf("slow fire: flames at y %.1f and out of the cockpit, %.1f s after the hit", p->firstAt, now() - p->t0);
    burnOut(*p, g_set.delay + 5 + 60 * g_set.burnMinutes, 0, 3, p->firstAt);
    firstOpening(p);
    if (p->low) p->roofAt = now();
    later(*p, 5, [=] {
        if (p->otherAt < 1e8f) burnOut(*p, g_set.delay + 60 * g_set.burnMinutes, 0, 2, p->otherAt), logf("slow fire: flames at y %.1f, %.1f s after the hit", p->otherAt, now() - p->t0);
        later(*p, 3.5, [=] { otherOpening(p); });
        if (!p->low) later(*p, g_set.delay, [=] { blowUp(p); });
    });
}
bool makeRoom() {  // the oldest fire gives way, and of the last one those in its cabin
    for (size_t i = 0; i < g_crashes.size(); ++i) {
        std::deque<Crash>::iterator it = g_crashes.begin() + ptrdiff_t(i);
        const bool last = i + 1 == g_crashes.size();
        for (size_t k = 0; k < it->loops.size(); ++k) if (!last || it->loops[k].inside) {
            fx::stop(it->loops[k].h, true), it->loops.erase(it->loops.begin() + ptrdiff_t(k));
            return true;
        }
    }
    return false;
}
// A burst of fuel somewhere on the aircraft, as large as it's told: what changes there changes behind it.
void burst(Crash& c, Vector3 off, float wide) {
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, off);
    bang(at, 4, 1.f, false);
    fx::once("exp_grd_veh_heli", at, g_tuneBlast * wide);
    fx::once("exp_grd_petrol_pump", at, 0.8f * g_tuneBlast * wide);
    shake(at, 0.4f);
}
// A large fire at the main wheels, on the ground on either side of the hull; as high as the wing, or as the hull once it lies on its belly.
void wheelFire(Crash* p) {
    if (p->wheelsBurn || p->heli || p->plain || !ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    p->wheelsBurn = true;
    const Vector3 at = pos(p->v);
    for (float side : {-1.f, 1.f}) {
        const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(p->v, int(joaat(side > 0 ? "gear_rr" : "gear_rl")));
        Vector3 q = V(side * 0.07f * p->length, -0.04f * p->length, 0);
        if (b > 0) {
            const Vector3 d = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(p->v, b) - at;
            const auto along = [&](Vector3 w) { const Vector3 u = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, w) - at; return d.x * u.x + d.y * u.y + d.z * u.z; };
            q = V(along(V(1, 0, 0)), along(V(0, 1, 0)), 0);
        }
        q.x = side * std::max(std::fabs(q.x), 0.055f * p->length);
        const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, q);
        const float down = std::clamp(w.z - ground(w, nullptr, p->v), 0.5f, 0.2f * p->length);
        blaze(*p, V(q.x, q.y, -down), g_fire[1] * std::max(down, 0.09f * p->length), 60 * g_set.burnMinutes, true);
    }
    logf("the wheels burn");
}
void overWith(Crash* p) {  // burnt out, whole: nothing more happens to it by itself
    for (Craft& f : g_craft) if (same(f.v, p->v)) f.alive = false, f.burnt = true, f.burning = false, f.smoulder = false;
    if (ENTITY::DOES_ENTITY_EXIST(p->v)) killInside(p->v);
}
// The roof opens in a burst: the new hull was made before, and is only shown now. which: 0 the first, 1 the other, 2 both at once.
void roofBursts(Crash* p, int which, int tries = 0) {
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    const wreck::Shape* s = wreck::planOf(p->v);
    if ((!s || (which != 1 && !wreck::made(p->v))) && tries < 100) {
        if (which == 2 && tries % 5 == 4) breakUp(p->v, p->span, p->length, p->front, p->back, p->bottom, p->heli, rnd(1.f, 90.f));  // the one made ahead didn't fit any more: once more (nothing while one is being made)
        later(*p, 0.1, [=] { roofBursts(p, which, tries + 1); });
        return;
    }
    if (!s) { if (which != 1) cockpitBurns(*p, 60 * g_set.burnMinutes); p->roofAt = now(), overWith(p); return; }  // its hull can't be changed: no openings then
    std::vector<wreck::Opening> all = which == 0 || s->next.empty() ? s->open : s->next;
    if (which == 1 && all.size() < 2 && s->next.empty()) { overWith(p); return; }  // a small one has only the one
    if (which == 1) all.erase(std::remove_if(all.begin(), all.end(), [&](const wreck::Opening& o) { return std::fabs(o.y - s->open[0].y) < 0.1f; }), all.end());
    const float top = s->zc + 0.95f * s->r, r = s->r;
    for (const wreck::Opening& o : all) burst(*p, V(0, o.y, top), 1.1f * o.along);
    logf("the roof: opening %s in a burst, %.1f s after the hit", which == 2 ? "1 and 2" : which ? "2" : "1", now() - p->t0);
    const double burnFor = 60 * g_set.burnMinutes;
    if (which != 1) later(*p, 0.8, [=] { wheelFire(p); });
    if (which == 1) {
        const float y = all.empty() ? 1e9f : all[0].y;
        p->otherAt = y;
        if (y < 1e8f) burnOut(*p, burnFor, 0, 2, y);
        later(*p, 0.12, [=] { otherOpening(p), overWith(p); });
        return;
    }
    later(*p, 0.12, [=] { wreck::letSee(p->v); });
    p->roofAt = now(), p->firstAt = s->open[0].y;
    later(*p, 0.3, [=] { burnOut(*p, burnFor, 0, 3), firstOpening(p); if (which == 2) overWith(p); });
    (void)r;
}
// The fire is in the cabin: it's seen through the windows only, and just smoke comes out, until the roof bursts open, first here, then there.
void cabinFire(Crash* p, int tries) {
    if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
    const wreck::Shape* s = wreck::planOf(p->v);
    if (!s) { if (tries < 120) later(*p, 0.1, [=] { cabinFire(p, tries + 1); }); else cockpitBurns(*p, 60 * g_set.burnMinutes), p->roofAt = now(), overWith(p); return; }
    const bool jumbo = modelOf(p->v) == 0x719E595BD68E4625ull, little = s->len < 30;
    const float r = s->r, from = s->glass.y - 1.6f * r, to = s->lo.y + (little ? 0.42f : 0.3f) * s->len;
    // As high as the lower edge of the windows: any lower and the backs of the seats hide it, any higher and it comes out through the roof. The 747's main deck lies far below the middle.
    const float size = jumbo ? 2.4f : g_tuneIn[0] * r, up = jumbo ? -4.45f : s->zc + (little ? 0.3f : g_tuneIn[1]) * r, aside = jumbo ? 2.6f : (little ? 0.45f : g_tuneIn[2]) * r;
    const double burnFor = 60 * g_set.burnMinutes;
    const int n = std::clamp(int((from - to) / (0.8f * r)), 5, s->len < 30 ? 8 : 15);
    for (int i = 0; i < n; ++i) {  // from the first opening on, to both ends
        const float y = from + (to - from) * (float(i) + 0.5f) / float(n);
        for (int k = -1; k < 2; k += 2) later(*p, 0.1 + 3.0 * std::fabs(y - s->open[0].y) / s->len * rnd(0.8f, 1.2f), [=] {
            if (p->loops.size() >= 60 || !ENTITY::DOES_ENTITY_EXIST(p->v)) return;
            const float z = size;
            const Vector3 off = V(float(k) * aside, y + rnd(-0.2f, 0.2f) * r, up);
            const int h = g_tuneIn[3] > 2.5f ? fx::loop(g_inName.c_str(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, off), z) : fx::on(g_inName.c_str(), p->v, off, z);
            if (h > 0) p->loops.push_back({h, now() + burnFor * rnd(0.6f, 0.9f), true}), p->loops.back().lick = g_tuneIn[3] > 1.5f ? 0 : z, p->loops.back().inside = true;
        });
    }
    logf("cabin fire: %d places on either side, %.1f s after the hit", n, now() - p->t0);
    later(*p, 2, [=] { if (g_set.brigade) g_calls.push_back(p->v); });
    later(*p, 8, [=] { roofBursts(p, 0); });
    later(*p, 13.5, [=] { roofBursts(p, 1); });
}
Crash& record(const Craft& f) {
    if (g_crashes.size() >= 6) letGo(g_crashes.front()), g_crashes.pop_front();
    if (g_crashes.size() >= 4) sweep(g_crashes[g_crashes.size() - 4]);  // only the last four keep it
    g_crashes.emplace_back();
    Crash& c = g_crashes.back();
    c.plain = f.plain, c.heli = f.heli, c.front = f.front, c.back = f.back, c.bottom = f.bottom;
    c.v = f.v, c.at = pos(f.v), c.t0 = now(), c.length = f.length, c.span = f.span;
    c.s = std::clamp(std::pow(std::max(f.length, f.span) / 70.f, 0.9f), 0.14f, 1.15f) * g_set.size;
    return c;
}
// slowAt: hit there (along the hull), it burns for a while first
bool roofy(const Craft& c);
void begin(Craft& f, Vector3 vel, bool blown, bool whole = false, float slowAt = 1e9f) {
    Crash& c = record(f);
    const float over = pos(f.v).z - ground(pos(f.v), nullptr, f.v);
    const bool sky = g_airFix && slowAt > 1e8f && (over > 8.f + 0.3f * f.length && over < 400.f || (over >= 400.f && (len(vel) > 25.f || now() - f.flewAt < 15)) || (f.over && over > 0.22f * f.length + 3.f));
    if (sky) ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(f.v, TRUE);  // far from you there's no ground yet: it fell through, to 340 m below
    if (sky && now() - f.flewAt < 15 && len(vel) < 0.5f * len(f.flew)) {  // it hung there already: it goes on the way it flew
        logf("in the air: it had stopped at %.0f km/h, it flew at %.0f before", len(vel) * 3.6f, len(f.flew) * 3.6f);
        vel = V(f.flew.x * 0.6f, f.flew.y * 0.6f, std::min(f.flew.z, -3.f));
    }
    c.speed = len(vel);
    const float flat = std::hypot(vel.x, vel.y);
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(f.v);
    c.dir = flat > 2.f ? V(vel.x / flat, vel.y / flat, 0) : V(fw.x, fw.y, 0);
    if (f.frozen) f.frozen = f.told = f.over = false, ENTITY::FREEZE_ENTITY_POSITION(f.v, FALSE);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(f.v, TRUE, TRUE);
    const bool roofed = g_set.dented && !g_set.broken && roofy(f);  // its roof burns through, and only round that it's black
    c.roof = roofed;
    if (!roofed && !f.plain) char_(f.v);
    Crash* p = &c;
    const float down = blown ? vel.z : std::max(vel.z * 0.2f, -8.f);  // hit: the ground took most of it
    const bool hand = f.fallAt > 0 && f.fall.hand;  // it was carried down already
    const auto on = [p, vel, down, sky, hand] {  // it goes on
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        if (sky && !p->heli) letFall(p->v, V(vel.x * 0.8f, vel.y * 0.8f, std::min(vel.z, -3.f))), dropIt(p->v, V(vel.x * 0.8f, vel.y * 0.8f, std::min(vel.z, -3.f)), hand);
        else if (p->speed > 5.f) ENTITY::SET_ENTITY_VELOCITY(p->v, V(vel.x * 0.4f, vel.y * 0.4f, down));
    };
    weigh(f.v, f.length);
    if (whole) {
        c.blast = 4, f.burnt = true;
        // Not dead: a dead one that burns the game blows up itself some seconds later, with everything off it.
        VEHICLE::SET_VEHICLE_ENGINE_ON(f.v, FALSE, TRUE, TRUE);
        VEHICLE::SET_VEHICLE_UNDRIVEABLE(f.v, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(f.v, TRUE);
        if (slowAt > 1e8f) killInside(f.v);
        on();
    } else if (blown) on();
    else later(c, 0.18, [p, on] { if (ENTITY::DOES_ENTITY_EXIST(p->v)) VEHICLE::EXPLODE_VEHICLE(p->v, TRUE, FALSE, Entity{}), on(); });  // black by then, and behind the fire
    float up = c.at.z - ground(c.at, nullptr, f.v);
    // The rays found nothing at all: with it standing still, the ground is right under it (one shot on the runway counted as 500 m up, and fell a crater into it).
    if (up > 400.f && c.speed < 15.f && !f.heli) up = std::fmax(0.f, -f.bottom);
    c.air = up > 8.f + 0.3f * f.length || sky;
    if (!c.air) c.ground = c.at.z - up;
    logf("%s: %.0f m long, %.0f m wide, %.0f km/h, %.0f m up, at %.1f %.1f %.1f, model %llX%s", blown ? "blown up" : whole ? "burnt out" : "crashed", f.length, f.span, c.speed * 3.6f, up, c.at.x, c.at.y, c.at.z, (unsigned long long)modelOf(f.v), same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(f.v, -1), me()) ? ", you fly it" : "");
    if (slowAt < 1e8f) {
        c.firstAt = slowAt;
        if (brigadeComes(c.at)) {
            c.calm = true, wreck::keepBack(f.v);
            breakUp(f.v, f.span, f.length, f.front, f.back, f.bottom, f.heli, rnd(1.f, 90.f), slowAt);
            return cabinFire(p, 0);
        }
        breakUp(f.v, f.span, f.length, f.front, f.back, f.bottom, f.heli, rnd(1.f, 90.f), slowAt);
        return slowFire(p, 0);
    }
    if (!c.air) return onGround(c);
    if (c.plain) return;
    if (sky && c.roof) wreck::keepBack(f.v), breakUp(f.v, f.span, f.length, f.front, f.back, f.bottom, f.heli, rnd(1.f, 90.f));  // made while it falls: the openings are there when it's down
    const float S = 6.5f * c.s;
    fx::once("exp_air_veh_heli", c.at, S * g_blast * 1.3f);
    fx::once("exp_air_veh_plane", c.at + c.dir * (8.f * c.s), S * g_blast * 1.2f);
    shake(c.at, c.s);
    for (int i = 0; i < 3; ++i) {
        const int h = fx::on(i ? "veh_engine_fire_plane" : "ent_amb_fire_refinery_stack", f.v, V(i == 1 ? 6.f * c.s : i == 2 ? -6.f * c.s : 0, i ? 0.f : -4.f * c.s, 1.f), S * (i ? 0.6f : 0.8f));
        if (h > 0) c.trail.push_back(h);
    }
}
void lookForCraft() {
    static std::vector<Entity> all(1024);
    const int n = std::min(int(all.size()), worldGetAll(VH_WORLD_VEHICLES, all.data(), int(all.size())));
    const double t = now();
    for (int i = 0; i < n; ++i) {
        const Entity& e = all[size_t(i)];
        const auto it = std::find_if(g_craft.begin(), g_craft.end(), [&](const Craft& c) { return same(c.v, e); });
        if (it != g_craft.end()) {
            it->seen = t;
            if (it->burnt && !it->alive && !(VEHICLE::IS_VEHICLE_DRIVEABLE(e, FALSE, FALSE) & 0xFF)) continue;  // burnt out in one piece: still that one. A new one with its number can be driven
            // whole although it was over with: another aircraft that got the number of one that's gone, or the same one mended
            if (it->alive || t - it->at < 3 || ENTITY::GET_ENTITY_HEALTH(e) <= 0) continue;
            for (size_t j = 0; j < g_heavy.size(); ++j) if (same(g_heavy[j].v, e)) {
                if (g_heavy[j].fixed) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
                g_heavy.erase(g_heavy.begin() + ptrdiff_t(j));
                break;
            }
            g_craft.erase(it);
        }
        const uint64_t m = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e);  // 64 bits: the SDK's Hash is too short for it
        static std::map<uint64_t, int> kinds;  // 1 a plane, 2 a helicopter
        const auto k = kinds.find(m);
        int kind = 0;
        if (k != kinds.end()) kind = k->second;
        else kind = kinds[m] = yes(0x535078529427C5E3ull, m) ? 1 : yes(0x6241EB3F464A92E9ull, m) ? 2 : 0;
        if (kind != 1) continue;  // no helicopters (the user's wish): theirs is the game's own crash
        if (ENTITY::GET_ENTITY_HEALTH(e) < 999 && wreck::wasHere(m, pos(e))) {  // a wreck taken away, that the game has brought back (a new one at the gate isn't hurt)
            Entity v = e;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
            logf("wreck: brought back by the game, taken away again%s", ENTITY::DOES_ENTITY_EXIST(e) ? " (still there)" : "");
            continue;
        }
        Craft c;
        c.v = e, c.p = pos(e), c.plain = m == kFighter, c.heli = kind == 2, c.seen = t;
        alignas(16) float a[4] = {}, b[4] = {};
        vh::invoke<void>(0x2FAB58182347222Aull, m, reinterpret_cast<uint64_t>(a), reinterpret_cast<uint64_t>(b));
        if (b[0] > a[0] && b[1] > a[1] && b[1] - a[1] < 200) c.span = b[0] - a[0], c.length = b[1] - a[1], c.front = b[1], c.back = a[1], c.bottom = a[2];
        c.alive = ENTITY::GET_ENTITY_HEALTH(e) > 0;
        for (const Crash& w : g_crashes) if (same(w.v, e)) c.alive = false, c.burnt = true;  // a wreck of ours, seen anew
        g_craft.push_back(c);
#ifdef LAB
        logf("aircraft %016llX: %.0f x %.0f m, at %.0f %.0f %.0f, %s", (unsigned long long)m, c.length, c.span, c.p.x, c.p.y, c.p.z, c.alive ? "whole" : "a wreck");
#endif
    }
    g_craft.erase(std::remove_if(g_craft.begin(), g_craft.end(), [&](const Craft& c) { return c.seen < t; }), g_craft.end());
}
// How far the lowest end of it is from the ground: nose, tail, wing tips or belly.
float clearance(const Craft& c) {
    const Vector3 ends[5] = {V(0, c.front * 0.95f, c.bottom * 0.4f), V(0, c.back * 0.95f, c.bottom * 0.2f), V(c.span * 0.48f, 0, 0), V(c.span * -0.48f, 0, 0), V(0, 0, c.bottom)};
    float least = 1e9f;
    for (const Vector3& e : ends) {
        const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, e);
        least = std::fmin(least, q.z - ground(q, nullptr, c.v, true));
    }
    return least;
}
bool touches(const Craft& c) { return clearance(c) < 0.6f + 0.065f * c.length; }
// ---- Rockets: only one into the middle of the hull blows an aircraft up; anywhere else what was hit comes off at its joint ----
// Where explosions are going on in this very moment, in a box round the aircraft: the game only says whether there's one in a box, so the box is halved again and again.
struct Box { Vector3 lo, hi; int k; };
std::vector<Vector3> blastsAt(const Craft& c) {
    std::vector<Vector3> out;
    const float R = 0.55f * std::max(c.length, c.span) + 2.f;
    const auto in = [](const Box& b) { return (FIRE::IS_EXPLOSION_IN_AREA(-1, b.lo, b.hi) & 0xFF) != 0; };
    std::vector<Box> todo{{c.p - V(R, R, 0.3f * R + 4.f), c.p + V(R, R, 0.3f * R + 4.f), 0}};
    if (!in(todo[0])) return out;
    for (int asked = 0; !todo.empty() && asked < 600 && out.size() < 8;) {
        const Box b = todo.back();
        todo.pop_back();
        if (b.k >= 24) {
            const Vector3 at = (b.lo + b.hi) * 0.5f;
            bool known = false;
            for (const Vector3& o : out) known |= len(o - at) < 0.5f;
            if (!known) out.push_back(at);
            continue;
        }
        Box x = b, y = b;
        x.k = y.k = b.k + 1;
        if (b.k % 3 == 0) x.hi.x = y.lo.x = (b.lo.x + b.hi.x) / 2;
        else if (b.k % 3 == 1) x.hi.y = y.lo.y = (b.lo.y + b.hi.y) / 2;
        else x.hi.z = y.lo.z = (b.lo.z + b.hi.z) / 2;
        asked += 2;
        if (in(x)) todo.push_back(x);
        if (in(y)) todo.push_back(y);
    }
    return out;
}
// One explosion lasts some frames: it counts once. Our own don't count.
bool fresh(Craft& c, Vector3 at, double t) {
    for (const Ours& o : g_ours) if (t - o.t < 1.5 && len(o.at - at) < 1.5f) return false;
    c.hits.erase(std::remove_if(c.hits.begin(), c.hits.end(), [&](const Ours& o) { return t - o.t > 0.5; }), c.hits.end());
    for (Ours& o : c.hits) if (len(o.at - at) < 1.5f) { o.t = t; return false; }  // still the same one going on
    c.hits.push_back({at, t});
    return true;
}
Vector3 inCraft(const Craft& c, Vector3 at) {  // seen from the aircraft: right, ahead, up
    const Vector3 o = pos(c.v), d = at - o;
    const auto along = [&](Vector3 way) { const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(c.v, way) - o; return d.x * w.x + d.y * w.y + d.z * w.z; };
    return V(along(V(1, 0, 0)), along(V(0, 1, 0)), along(V(0, 0, 1)));
}
int boneOf(const Craft& c, const char* n) { return ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(c.v, int(joaat(n))); }
// What comes off for a hit at h (as the aircraft sees it); empty and *mid: the middle of the hull.
std::vector<int> hitParts(const Craft& c, Vector3 h, bool* mid, int* motor) {
    std::vector<int> out;
    const uint64_t o = objectOf(c.v);
    const auto on = [&](int b) { return b > 0 && std::find(c.off.begin(), c.off.end(), b) == c.off.end() && partOn(o, b); };
    const auto where = [&](int b) { return inCraft(c, ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(c.v, b)); };
    const float r = std::clamp(0.045f * c.length, 0.6f, 3.5f), ax = std::fabs(h.x), half = c.span / 2, near_ = std::clamp(0.045f * c.length, 1.2f, 3.2f);
    const bool right = h.x > 0;
    *mid = false;
    for (const char* n : {"gear_f", "gear_rl", "gear_rr", "gear_lm1", "gear_rm1", "engine_l", "engine_r"}) {  // wheels, and engines beside the hull
        const int b = boneOf(c, n);
        if (!on(b)) continue;
        const Vector3 q = where(b);
        // a leg hangs down from its joint: only a hit below that is one on the wheels, not on the wing over them
        if (n[0] == 'g' ? h.z < q.z - 0.25f && std::hypot(q.x - h.x, q.y - h.y) < near_ : len(q - h) < near_) { if (n[0] == 'g') out.push_back(b); else *motor = b; return out; }  // an engine stays: only its fan would drop out
    }
    if (h.y < c.back + 0.2f * c.length) {  // the tail
        const int side = boneOf(c, right ? "elevator_r" : "elevator_l"), fin = boneOf(c, "tail"), rudder = boneOf(c, "rudder");
        if (ax > 1.2f * r && on(side)) out.push_back(side);
        else if (on(fin)) out.push_back(fin);
        else if (on(rudder)) out.push_back(rudder);
        else if (on(side)) out.push_back(side);
        return out;
    }
    if (ax > 1.25f * r) {  // a wing: at its joint all of it, farther out what hangs there
        const int wing = boneOf(c, right ? "wing_r" : "wing_l");
        if (!on(wing)) return out;
        if (ax > 0.25f * half) {  // one part only, the nearest; an engine and what it hangs from lie at the same place: the engine is the one farther ahead
            // An engine hangs well under the wing. Only its fan can come off, out of the cowling, and that looks wrong: it stays.
            const int tip = boneOf(c, right ? "aileron_r" : "aileron_l");
            const Vector3 root = where(wing), end = tip > 0 ? where(tip) : root;
            const auto engine = [&](const Vector3& q) { return tip > 0 && std::fabs(end.x) > 1 && q.z < root.z + (end.z - root.z) * std::fabs(q.x / end.x) - 0.05f * half; };
            int best = 0;
            Vector3 at{};
            float least = 1.6f * near_;
            for (int b = 1; b < 300; ++b) {
                if (b == wing || !on(b)) continue;
                const Vector3 q = where(b);
                const float d = std::hypot(q.x - h.x, q.y - h.y);
                if (ax < 0.34f * half && h.z > q.z + 0.5f) continue;  // so near the hull only what hangs under the wing: from above it's the wing's joint
                if (q.x * h.x <= 0 || std::fabs(q.x) < 0.2f * half || q.y < c.back + 0.25f * c.length || d > 1.6f * near_) continue;
                const bool same2 = best && std::fabs(q.x - at.x) < 0.6f && std::fabs(q.y - at.y) < 0.5f * near_;
                if (same2 ? q.y > at.y : d < least) best = b, at = q, least = std::min(least, d);
            }
            if (best && engine(at)) { *motor = best; return out; }
            if (best) out.push_back(best);
        }
        if (out.empty()) out.push_back(wing);
        return out;
    }
    if (h.y > c.front - 0.1f * c.length) {  // the nose: its wheels
        const int b = boneOf(c, "gear_f");
        if (on(b)) out.push_back(b);
        return out;
    }
    *mid = true;
    return out;
}
// Everything from a small jet up burns the airliners' way: in one piece, out of the roof.
bool roofy(const Craft& c) { return !c.plain && !c.heli && c.length > 12 && c.length > 0.9f * c.span; }
bool standing(const Craft& c) {
    const float up = c.p.z - ground(c.p, nullptr, c.v);
    return len(c.vel) < 15.f && (up < 0.22f * c.length + 3.f || (up > 400.f && len(c.vel) < 4.f));  // no ground found at all: it doesn't hang in the air
}
// A rocket into an engine, standing on the ground: the engine burns, then the fire runs on under the wing to the main wheels and stands round them, as high as the wing.
// Then the legs on that side give way, it leans over, and at last its roof burns through. It doesn't blow up: the fire brigade puts it out.
void engineFire(Craft& f, int motor) {
    f.smoulder = true;
    if (f.frozen) f.frozen = f.told = f.over = false, ENTITY::FREEZE_ENTITY_POSITION(f.v, FALSE);
    Crash& c = record(f);
    Crash* p = &c;
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(f.v);
    c.dir = V(fw.x, fw.y, 0), c.low = true, c.calm = true, c.grounded = true, c.wheelsBurn = true;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(f.v, TRUE, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(f.v, FALSE, TRUE, TRUE), VEHICLE::SET_VEHICLE_UNDRIVEABLE(f.v, TRUE), ENTITY::SET_ENTITY_INVINCIBLE(f.v, TRUE);
    const auto where = [&](int b) { return inCraft(f, ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(f.v, b)); };
    const Vector3 e = where(motor);
    const float side = e.x > 0 ? 1.f : -1.f;
    std::vector<Vector3> legs;  // the main wheels, that side's first
    for (const char* n : {side > 0 ? "gear_rr" : "gear_rl", side > 0 ? "gear_rm1" : "gear_lm1", side > 0 ? "gear_rl" : "gear_rr", side > 0 ? "gear_lm1" : "gear_rm1"}) if (const int b = boneOf(f, n); b > 0) legs.push_back(where(b));
    if (legs.empty()) legs.push_back(V(side * 0.08f * f.length, -0.04f * f.length, 0));
    const Vector3 below = V(e.x, e.y, 0);
    const float floor2 = -(f.p.z - ground(f.p, nullptr, f.v));  // the ground, as the aircraft sees it
    c.ground = f.p.z + floor2;
    const int w = boneOf(f, side > 0 ? "wing_r" : "wing_l");
    const float high = std::clamp((w > 0 ? where(w).z : 0.3f * f.bottom) - floor2, 1.5f, 9.f);  // up to the wing
    c.aim = V(legs[0].x * 0.6f, legs[0].y, floor2 + 0.5f * high);
    const double burnFor = 60 * g_set.burnMinutes;
    const auto fire = [=](float x, float y, float z, float tall, bool smoke) {  // tall: how high the flames are
        blaze(*p, V(x, y, z), (smoke ? 1.f : 0.8f) * g_tune[1] * tall, burnFor, z <= floor2 + 0.01f);
    };
    fire(e.x, e.y, e.z - 0.12f * high, 0.7f * high, true);
    fire(e.x, e.y - 0.6f * high, e.z - 0.2f * high, 0.6f * high, false);
    const Vector3 l0 = legs[0];
    later(c, 2.5, [=] { fire(e.x, e.y - 0.3f * high, floor2, 0.7f * high, false); });
    for (int i = 1; i <= 3; ++i) later(c, 3.0 + 0.8 * i, [=] { const float k = float(i) / 4.f; fire(e.x + (l0.x - e.x) * k, e.y + (l0.y - e.y) * k, floor2, (0.7f + 0.3f * k) * high, i == 2); });
    for (size_t i = 0; i < legs.size(); ++i) {
        const Vector3 l = legs[i];
        const double at = 6.2 + 1.3 * double(i);
        const int inner = 0, n = legs.size() > 2 ? 2 : 3;  // round them, so close that the wheels are hardly seen
        for (int k = 0; k < n; ++k) later(c, at + 0.5 * k, [=] {
            const bool in = k < inner;
            const float a = 6.2832f * float(k) / float(n) + (l.x > 0 ? 0.f : 3.1416f), r = 0.33f * high;
            fire(l.x + r * std::cos(a), l.y + r * std::sin(a), floor2, high * (in ? rnd(0.95f, 1.1f) : rnd(0.8f, 1.f)), true);
        });
    }
    later(c, 6.2, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        FIRE::START_SCRIPT_FIRE(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, V(l0.x, l0.y, floor2)), 25.f, Any(0), 1.0f, 0);
        logf("engine fire: it has reached the wheels, flames %.1f m high", high);
        if (g_set.brigade) g_calls.push_back(p->v);
    });
    // By then the legs on that side have burnt through: they give way, it goes down on its engine, and when it lies there the fire comes through the roof.
    later(c, 20.85, [=] {  // a burst hides that
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        burst(*p, V(l0.x, l0.y, floor2 + 0.4f * high), 1.3f * high);
        burst(*p, V((l0.x + e.x) / 2, (l0.y + e.y) / 2, floor2 + 0.35f * high), high);
    });
    later(c, 21, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        const uint64_t o = objectOf(p->v);
        int n = 0;
        ENTITY::FREEZE_ENTITY_POSITION(p->v, FALSE);
        for (const char* g : {side > 0 ? "gear_rr" : "gear_rl", side > 0 ? "gear_rm1" : "gear_lm1"}) if (const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(p->v, int(joaat(g))); b > 0 && o && partOn(o, b)) {
            partOff(o, b), ++n;
            for (Craft& q : g_craft) if (same(q.v, p->v)) q.off.push_back(b);
        }
        ENTITY::SET_ENTITY_VELOCITY(p->v, V(0, 0, -0.6f));  // awake
        Loose l;
        l.of = p->v, l.model = modelOf(p->v), l.reach = 0.75f * std::max(p->length, p->span), l.next = now() + 0.6;
        g_loose.push_back(l);
        logf("engine fire: %d legs gave way", n);
    });
    // Its engine takes the weight then, and gives in under it: it goes on leaning, round the wheels it still has on the other side.
    Vector3 pivot = V(-legs[0].x, legs[0].y, floor2);
    for (const Vector3& l : legs) if (side * l.x < side * pivot.x) pivot = V(l.x, l.y, floor2);
    later(c, 22.6, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        const Vector3 rot = ENTITY::GET_ENTITY_ROTATION(p->v, 2), foot = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, pivot);
        const Vector3 out = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, V(side * 10, 0, 0)) - pos(p->v);
        const float leans = std::asin(std::clamp(-out.z / 10, -1.f, 1.f));  // a 747 hardly does by itself: its engines hang low
        const float more = side * std::max(0.6f / std::max(6.f, std::fabs(e.x - pivot.x)), std::clamp(0.09f - leans, 0.f, 0.09f));
        const double from = now();
        ENTITY::FREEZE_ENTITY_POSITION(p->v, TRUE);
        for (int i = 1; i <= 70; ++i) later(*p, 0.02 * i, [=] {
            if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
            const float k = std::min(1.f, float(now() - from) / 1.4f), s = k * k * (3 - 2 * k);
            ENTITY::SET_ENTITY_ROTATION(p->v, V(rot.x, rot.y + more * s, rot.z), 2, TRUE);
            const Vector3 at = pos(p->v), d = foot - ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, pivot);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p->v, at + d, FALSE, FALSE, FALSE, -1.f);
        });
    });
    later(c, 25.5, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        const Vector3 a = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, V(10, 0, 0)) - pos(p->v);
        logf("engine fire: it leans %.1f degrees", std::asin(std::clamp(-a.z / 10, -1.f, 1.f)) * 57.3f);
        weigh(p->v, p->length);  // it lies now, and stays so
        for (const Loop& l : p->loops) if (l.stands) {  // the flames stand on the ground again, not in it
            const Vector3 q = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p->v, l.off);
            GRAPHICS::SET_PARTICLE_FX_LOOPED_OFFSETS(l.h, V(l.off.x, l.off.y, l.off.z + ground(V(q.x, q.y, q.z + 2), nullptr, p->v) - l.foot - q.z), V(0, 0, 0));
        }
    });
    later(c, 24.2, [=] {
        if (!ENTITY::DOES_ENTITY_EXIST(p->v)) return;
        p->roof = true, wreck::keepBack(p->v);
        breakUp(p->v, p->span, p->length, p->front, p->back, p->bottom, p->heli, rnd(1.f, 90.f));
    });
    later(c, 27, [=] { roofBursts(p, 2); });  // the second burst: both openings at once
    logf("engine fire: the engine at %.1f %.1f burns, %zu legs", e.x, e.y, legs.size());
}
int partsGone(const Entity& v) { return VEHICLE::GET_VEHICLE_NUM_OF_BROKEN_OFF_PARTS(v); }
void rocket(Craft& c, Vector3 at) {
    const double t = now();
    c.deaf = t + 0.35;  // what it costs the aircraft now is made good
    bool mid = false;
    const Vector3 h = inCraft(c, at);
    int motor = 0;
    const std::vector<int> parts = hitParts(c, h, &mid, &motor);
    logf("rocket: at %.1f %.1f %.1f of the aircraft: %s", h.x, h.y, h.z, mid ? "the middle, it blows up" : motor ? "an engine" : parts.empty() ? "nothing left there" : "off at the joint");
    if (mid && (c.burning || c.smoulder || !c.alive)) return;
    if (motor && c.alive && !c.burning && !c.smoulder && roofy(c) && standing(c) && brigadeComes(c.p)) engineFire(c, motor);
    if (mid) {
        if (standing(c) && g_set.delay > 0 && g_set.dented && !g_set.broken && roofy(c)) c.burning = true, begin(c, c.vel, false, true, h.y);
        else c.alive = false, begin(c, c.vel, false, true);
        return;
    }
    const uint64_t o = objectOf(c.v);
    // A wing that comes off would cost it all its health, and the game blows up what has none a few seconds later. Not while nothing can hurt it.
    // (An engine hit costs it as much, although it stays on.)
    if (c.alive) {
        ENTITY::SET_ENTITY_INVINCIBLE(c.v, TRUE), c.safe = t + 1.5;
        if (ENTITY::GET_ENTITY_HEALTH(c.v) > 0) ENTITY::SET_ENTITY_HEALTH(c.v, 1000, Entity{}, FALSE, FALSE);
    }
    for (int b : parts) {
        const int before = partsGone(c.v);
        const uint64_t got = partOff(o, b);
        c.off.push_back(b);
        logf("  part %d %s (%llX, %d gone before, %d now)", b, got > 1 || partsGone(c.v) > before ? "came off" : "stays", got, before, partsGone(c.v));
    }
    if (parts.empty()) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(c.v, TRUE, TRUE);
    Loose l;
    l.of = c.v, l.model = modelOf(c.v), l.reach = 0.75f * std::max(c.length, c.span), l.next = t + 0.6;
    g_loose.push_back(l);
}
// Somebody else's aircraft with another one in its way, whole or a wreck: on the ground it brakes, stands and waits until the way is clear; coming in to land it stays above it.
bool g_yieldMe = false;  // tests: yours as well
// The game moves its traffic along by itself, whatever speed it's given (tried: braked, one rolled on at 140 km/h into the wreck). So it's held, and moved here: slower and slower, or up and over.
void yieldTo(Craft& c, double t) {
    if (t >= c.yieldLook && !(c.frozen && c.over)) {  // (once it goes round again it doesn't come back: let go, the game doesn't fly it on, it falls)
        c.yieldLook = t + 0.25;
        const Entity pilot = VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1);
        const float speed = c.frozen ? c.glide : len(c.vel);
        if ((pilot.a || pilot.b) && same(pilot, me())) c.yours = true;
        const bool theirs = pilot.a || pilot.b ? g_yieldMe || !same(pilot, me()) : !c.yours && (speed > 3.f || c.told);  // mostly there's nobody at the controls; but not one you've left
        const float up = c.p.z - ground(c.p, nullptr, c.v, true), stands = 0.22f * c.length + 3.f;  // far from you there's no ground: 500 then
        const bool flies = std::hypot(c.vel.x, c.vel.y) > 30.f || c.over;  // one put down from a few metres isn't coming in to land
        // One that waits is on the ground, and so is a slow one without any ground found under it: else it took the way for clear every time the ray found nothing, and drove on.
        bool low = up < stands || (c.frozen && !c.over) || (up > 400 && !flies && !aloft(c.v, c.length));
        float nearest = 1e9f, topZ = -1e9f, lead = 0;
        if (theirs && (low || flies) && (low || up > 400 || (up < 90 && c.vel.z < 1.f) || c.over)) {
            const Vector3 f = speed > 3.f && !c.frozen ? c.vel : c.frozen ? c.way : ENTITY::GET_ENTITY_FORWARD_VECTOR(c.v);
            const float flat = std::max(0.1f, std::hypot(f.x, f.y)), fx2 = f.x / flat, fy2 = f.y / flat, wide = 0.3f * c.span + 3.f;
            for (const Craft& o : g_craft) {
                if (&o == &c || (o.heli && o.alive) || len(o.p - c.p) > 1000.f) continue;
                const float above = c.p.z - o.p.z;
                const bool level = low || (up > 400 && std::fabs(above) < 9.f && std::fabs(c.vel.z) < 1.f), airborne = o.alive && len(o.vel) > 25.f;  // that one's flying itself
                if (airborne || above < -12.f || above > (level ? 25.f : 90.f) || !ENTITY::DOES_ENTITY_EXIST(o.v)) continue;
                const float goes = level && o.alive ? std::max(0.f, o.vel.x * fx2 + o.vel.y * fy2) : 0.f;  // it rolls on ahead: only what one is faster than that counts
                const float look = level ? std::max(0.f, speed * speed - goes * goes) / 5.f + 40.f : 900.f;
                if (len(o.p - c.p) > look + 90.f) continue;
                for (const Vector3& e : {V(0, 0, 0), V(0, o.front, 0), V(0, o.back, 0), V(0.35f * o.span, 0, 0), V(-0.35f * o.span, 0, 0)}) {
                    const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o.v, e) - c.p;
                    const float ahead = w.x * fx2 + w.y * fy2 - c.front, off = std::fabs(w.x * fy2 - w.y * fx2);
                    if (off < wide + (level ? 0.f : 0.05f * std::max(0.f, ahead)) && ahead > (c.over ? -1.6f * c.length : -0.2f * c.length) && ahead < look && ahead < nearest) nearest = ahead, topZ = o.p.z, low = level, lead = goes;
                }
            }
            if (nearest < 1e8f && !c.frozen) {
                // in the air it goes on down as long as it can still stop behind the other one after it has touched down
                const float down = std::max(0.f, c.p.z - topZ), touch = low ? 0.f : down / std::max(1.f, -c.vel.z) * speed;
                const bool meets = low || (c.vel.z < 1.f && down + c.vel.z * nearest / std::max(10.f, speed) < 15.f);
                if (low || (meets && ENTITY::GET_ENTITY_HEALTH(c.v) > 0 && nearest - touch < speed * speed / 9.f + 60.f)) {
                    if (low ? nearest < std::max(0.f, speed * speed - lead * lead) / 5.f + 40.f && (lead < 1.f || nearest < 30.f || speed > lead + 2.f) : nearest < 420.f) {
                        c.frozen = true, c.over = !low, c.going = 0, c.cruise = speed, c.glide = speed, c.way = V(fx2, fy2, 0), c.here = c.p, c.climb = low ? 0.f : std::max(-5.f, c.vel.z);
                        c.tilt = ENTITY::GET_ENTITY_ROTATION(c.v, 2), c.offWas = c.off.size();
                        ENTITY::FREEZE_ENTITY_POSITION(c.v, TRUE);
                        logf("in the way: an aircraft %.0f m ahead of another one %s %.0f m long at %.0f km/h: it %s", nearest, low ? "on the ground," : "coming in,", c.length, speed * 3.6f, low ? "waits" : "goes over it");
                        c.told = true;
                    }
                }
            }
        }
        c.stopIn = nearest;
        if (nearest < 1e8f) c.clearAt = t + (c.over ? 0.3 : 2.5), c.going = 0;
        // Let go, the game has it at its full speed the very next moment, as if it had never stood: so it gathers speed here first.
        else if (c.frozen && !c.over && t > c.clearAt && c.going == 0) c.going = t;
        else if (c.frozen && !c.over && c.going > 0 && (c.glide > c.cruise - 0.6f || t > c.going + 7)) {
            c.going = 0;
            c.told = c.frozen = c.over = false;
            ENTITY::FREEZE_ENTITY_POSITION(c.v, FALSE), ENTITY::SET_ENTITY_VELOCITY(c.v, V(c.way.x * c.glide, c.way.y * c.glide, c.climb));
            c.freed = t, logf("in the way: clear again, it goes on");
        }
    }
#ifdef LAB
    if (t < c.freed + 8 && t > c.traced + 0.3) c.traced = t, logf("freed: %.1f s, %.0f km/h, at %.0f %.0f, way %.2f %.2f, says %.0f", t - c.freed, std::hypot(c.vel.x, c.vel.y) * 3.6f, c.p.x, c.p.y, c.way.x, c.way.y, ENTITY::GET_ENTITY_SPEED(c.v) * 3.6f);
    if (c.told && t > c.tell) c.tell = t + 1, logf("waits: at %.0f %.0f %.1f, %.0f km/h, nose %.0f degrees, climbs %.0f m/s, %.0f m to the other one%s", c.p.x, c.p.y, c.p.z, c.glide * 3.6f, c.tilt.x * 57.3f, c.climb, c.stopIn, c.over ? ", over it" : "");
#endif
    if (!c.frozen) return;
    const float dt = std::clamp(float(g_played - c.played), 0.f, 0.1f);
    if (c.over) {
        // Nose up first, and it climbs the way its nose points: level and straight up it looked like a lift.
        // (Radians: 0.2 is 11 degrees. One that comes in nose down gets it up faster.)
        const float raise = c.tilt.x < 0 ? 0.2f : 0.1f;
        c.tilt.x += std::clamp(1.2f * (0.2f - c.tilt.x), -raise, raise) * dt, c.tilt.y -= std::clamp(c.tilt.y, -0.1f, 0.1f) * dt;
        c.glide = std::min(110.f, std::max(c.glide, 45.f) + 2.5f * dt);
        c.climb += std::clamp(std::clamp(c.glide * std::sin(c.tilt.x), 0.f, 14.f) - c.climb, -6.f * dt, 6.f * dt);
        const float away = len(c.p - pos(me()));
        if (away > 1500.f || (away > 800.f && !(ENTITY::IS_ENTITY_ON_SCREEN(c.v) & 0xFF))) {
            const bool aboard = PED::IS_PED_IN_VEHICLE(me(), c.v, FALSE, FALSE, FALSE) & 0xFF;
            logf("in the way: gone round, %.0f m away now%s", away, aboard ? ", let go" : ", taken out");
            c.told = c.frozen = c.over = false;
            if (aboard) { ENTITY::FREEZE_ENTITY_POSITION(c.v, FALSE), ENTITY::SET_ENTITY_VELOCITY(c.v, V(c.way.x * c.glide, c.way.y * c.glide, 3.f)); return; }
            // With its crew as well: let go with a pilot in it the game didn't fly it on, it stood still 190 m up and burnt there.
            for (int i = -1; i < 80; ++i) {
                Entity e = VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, i);
                if (e.a || e.b) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE), ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
            }
            Entity e = c.v;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE), VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&e)), c.alive = false;
            return;
        }
    }
    else if (c.going > 0) c.glide = std::min(c.cruise, c.glide + 2.8f * dt), c.climb = 0;
    else if (c.glide > 0) {
        const float need = c.glide * c.glide / (2 * std::max(1.f, c.stopIn - 14.f));
        c.glide = std::max(0.f, c.glide - (need < 1.2f && c.glide > 8.f ? 0.6f : std::clamp(need, 1.2f, 16.f)) * dt), c.climb = 0;
        if (c.glide < 0.4f) c.glide = 0;
    }
    // From where it was put last, not from where it is: in the air the game pulls it back to its own height every frame, and it never got higher.
    if (len(c.here - c.p) > 60.f) c.here = c.p;  // somebody has put it elsewhere
    // Standing it has to be held as well: the game drew it on at its own pace all the while, through the other one, and on going on it sprang back.
    if (c.glide <= 0 && !c.over && len(c.here - c.p) < 0.02f) return;
    if (c.stopIn < 1e8f) c.stopIn -= c.glide * dt;
    c.here = V(c.here.x + c.way.x * c.glide * dt, c.here.y + c.way.y * c.glide * dt, c.here.z + c.climb * dt);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, c.here, FALSE, FALSE, FALSE, -1.f);
    if (c.over) ENTITY::SET_ENTITY_ROTATION(c.v, c.tilt, 2, FALSE);
}
// While it goes round it can be shot down as at any other time: hit, it falls the way it was going.
void shotOver(Craft& c, double t) {
    c.flew = c.vel = V(c.way.x * c.glide, c.way.y * c.glide, c.climb), c.flewAt = t;
    if (ENTITY::GET_ENTITY_HEALTH(c.v) > 0) {
        if (!g_set.joints || c.plain || len(c.p - pos(me())) > 500.f) return;
        for (const Vector3& at : blastsAt(c)) if (c.alive && fresh(c, at, t)) rocket(c, at);
        if (!c.alive || c.off.size() == c.offWas) return;
        logf("in the way: it lost a part going round: it falls");
        c.frozen = c.told = c.over = false;
        c.fallAt = t, c.fall = Fall{}, c.fall.v = V(c.flew.x * 0.8f, c.flew.y * 0.8f, -4.f);
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(c.v, TRUE), letFall(c.v, c.fall.v);
        return;
    }
    logf("in the way: shot down going round");
    c.alive = false, begin(c, c.flew, true, true);
}
#ifdef LAB
Entity g_follow{};  // tests: what becomes of it
double g_followTill = 0;
void follow() {
    static double next = 0;
    const double t = now();
    if (t > g_followTill || t < next || !ENTITY::DOES_ENTITY_EXIST(g_follow)) return;
    next = t + 0.4;
    const Vector3 p = pos(g_follow), v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, g_follow, FALSE);
    logf("follow: at %.0f %.0f %.1f, %.1f up, %.0f km/h, %.1f down, health %d, waits %d, dummy %d, ground there %d", p.x, p.y, p.z, p.z - ground(p, nullptr, g_follow), len(v) * 3.6f, -v.z, int(ENTITY::GET_ENTITY_HEALTH(g_follow)), int(ENTITY::IS_ENTITY_WAITING_FOR_WORLD_COLLISION(g_follow) & 0xFF), int(VEHICLE::GET_VEHICLE_IS_DUMMY(reinterpret_cast<Any>(&g_follow)) & 0xFF), int(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(g_follow) & 0xFF));
}
int g_jitter = 0;  // tests: so many lines on how evenly the frames come
#endif
// One that's coming down hard gets its new hull now, unseen: made only after the hit it was there 5 to 7 s later, as the game's models change all the while then. It opens at the hit.
bool roofy(const Craft& c);
void ahead(Craft& c, double t) {
    if (t < c.earlyLook || !g_set.dented || g_set.broken || !roofy(c) || c.burning || c.smoulder || c.burnt) return;
    c.earlyLook = t + 0.25;
    const float fast = std::hypot(c.vel.x, c.vel.y);
    const bool mine = fast > 25.f && same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1), me());  // the one you fly: as soon as it's up, and kept as long as you do
    float up = 0;
    const auto high = [&] { up = c.p.z - ground(c.p, nullptr, c.v); return up; };
    if (c.early > 0) {
        if (t > c.early + 1 && wreck::stale(c.v)) { wreck::forget(c.v); if (!wreck::holds(c.v)) c.early = 0; return; }  // the game has finer models of it by now
        if (mine && high() > 6.f) c.early = t - 1.1, wreck::keepBack(c.v);
        else if (t > c.early + 20) { wreck::forget(c.v); if (!wreck::holds(c.v)) c.early = 0; }
        return;
    }
    if (len(c.p - pos(me())) > 700.f) return;
    if (mine ? high() < 0.12f * c.length + 5.f : c.vel.z > -7.f || high() > 400.f || up > -c.vel.z * 12.f) return;
    c.early = t;
    wreck::keepBack(c.v);
    breakUp(c.v, c.span, c.length, c.front, c.back, c.bottom, c.heli, rnd(1.f, 90.f));
    logf("ahead: %s, %.0f km/h down, %.0f m up: its hull is made now", mine ? "you're up with it" : "it comes down", -c.vel.z * 3.6f, up);
}
bool g_quiet = false;  // tests: follow them, but let nothing blow up
double g_fired = -99;  // when you shot last
void watch() {
    if (PED::IS_PED_SHOOTING(me()) & 0xFF) g_fired = now();
    static double next = 0;
    if (now() >= next) next = now() + 0.4, lookForCraft();
    if (g_craft.empty()) return;
    const double t = now();
    const Vector3 you = pos(me());
    static double ask = 0;
    if (t >= ask) {
        ask = t + 3;
        for (Craft& c : g_craft) if (c.alive && c.at > 0 && len(c.p - you) < 350.f) { loadParts(); break; }
    }
    for (Craft& c : g_craft) {
        if (t < c.next) continue;
        if (!c.alive) {  // a wreck: what is left on it can still be shot off
            if (!c.gone) c.gone = t;
            if (!g_set.joints || c.plain || c.heli || c.length <= 9 || g_quiet || t - c.gone < 5 || !ENTITY::DOES_ENTITY_EXIST(c.v)) continue;
            c.p = pos(c.v);
            if (len(c.p - you) > 500.f) { c.next = t + 0.5; continue; }
            for (const Vector3& at : blastsAt(c)) if (fresh(c, at, t)) rocket(c, at);
            continue;
        }
        if (!ENTITY::DOES_ENTITY_EXIST(c.v)) { c.alive = false; continue; }
        const Vector3 p = pos(c.v);
        const float d = float(g_played - c.played);
        if (c.at > 0 && d <= 0.0005f && t < c.at + 1 && !(ENTITY::IS_ENTITY_DEAD(c.v) & 0xFF)) continue;  // no time has gone by in the game
        const bool distant = len(p - you) > 900.f;
        c.next = distant ? t + 0.3 : 0;
        const Vector3 v = c.at > 0 && d > 0.001f ? (p - c.p) * (1.f / d) : V(0, 0, 0);
        // Put somewhere else by somebody, not flown: far too fast, or it says itself that it hardly moves, now and a moment ago.
        const float says = ENTITY::GET_ENTITY_SPEED(c.v);
        const bool moved = len(v) > 450.f || (len(v) > 12.f && std::max(says, c.said) < 0.4f * len(v));
        c.said = says;
        if (c.at > 0 && !distant && !g_quiet && c.alive) ahead(c, t);
        if (c.over) c.next = 0;  // carried on until it's out of sight
        if (c.at > 0 && (!distant || c.over) && !c.heli && c.length > 9 && !c.burning && !c.smoulder && !g_quiet && c.fallAt <= 0) yieldTo(c, t);
        if (!c.alive) continue;
#ifdef LAB
        if (g_jitter > 0 && says > 25.f && !distant && !c.frozen) --g_jitter, logf("jitter: clock %.1f ms, game %.1f ms, timer %d, way %.2f m, says %.1f, way by game's time %.1f, by clock %.1f", d * 1000, MISC::GET_FRAME_TIME() * 1000, MISC::GET_GAME_TIMER(), len(p - c.p), says, len(p - c.p) / std::max(0.0001f, MISC::GET_FRAME_TIME()), len(v));
#endif
        c.p = p, c.at = t, c.played = g_played;
        if (moved || c.frozen) { c.past.clear(); if (moved) c.vel = {}; else c.vel = v; if (c.over && !g_quiet) shotOver(c, t); if (moved || c.over || !c.alive) continue; }
        c.vel = v;
        if (c.fallAt > 0) {
            const float up = p.z - ground(p, nullptr, c.v);
            if (c.fall.hand && up < 0.3f + 0.065f * c.length) {
                logf("in the air: down, carried");
                c.fallAt = 0, c.alive = false, begin(c, c.fall.v, false, true);
                continue;
            }
            if (t - c.fallAt > 25 || p.z < -60 || (!c.fall.hand && up < 3.f + 0.12f * c.length)) c.fallAt = 0;
            else c.fall.step(c.v, std::clamp(d, 0.f, 0.1f), t, c.length);
        }
        else if (len(v) > 25.f && says > 0.6f * len(v)) c.flew = v, c.flewAt = t;  // (put back a little by the game, it seemed to fly backwards)
        else if (g_airFix && !c.heli && c.length > 9 && c.deaf > 0 && t - c.deaf < 20 && t - c.flewAt < 10 && len(v) < 3.f && says < 3.f && !distant && !c.burning && !c.smoulder && aloft(c.v, c.length)) {
            // the game carries it no further since it was hit: down it goes, the way it flew
            logf("in the air: it was hit and hangs there now, %.0f km/h before: it falls", len(c.flew) * 3.6f);
            c.frozen = c.told = c.over = false;
            c.fallAt = t, c.fall = Fall{}, c.fall.v = V(c.flew.x * 0.8f, c.flew.y * 0.8f, -4.f);
            ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(c.v, TRUE), letFall(c.v, c.fall.v);
        }
        c.past.push_back({t, v, says});
        while (c.past.size() > 2 && c.past[1].t < t - 0.22) c.past.erase(c.past.begin());
        const int left = ENTITY::GET_ENTITY_HEALTH(c.v);
        if (!distant && left < c.had2 - 60) logf("harm: %.0f m long, %d of its health left (%d before), %.0f km/h, at %.0f %.0f %.0f%s", c.length, left, c.had2, says * 3.6f, p.x, p.y, p.z, same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1), me()) ? ", you fly it" : "");
        c.had2 = left;
        const bool dead = left <= 0;  // first: the game blowing it up is some explosions at its engines and its nose, and those are no rockets
        if (!dead && g_set.joints && !c.plain && !c.heli && c.length > 9 && !g_quiet && len(p - you) < 500.f) {
            if (!c.set) c.set = true, VEHICLE::SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE(c.v, FALSE);
            for (const Vector3& at : blastsAt(c)) if (c.alive && fresh(c, at, t)) rocket(c, at);
            if (!c.alive) continue;
            if (c.safe > 0 && t > c.safe) { c.safe = 0; if (!c.burning && !c.smoulder) ENTITY::SET_ENTITY_INVINCIBLE(c.v, FALSE); }
            if (t < c.deaf + 0.3) {  // rockets don't wear it down as a whole
                if (ENTITY::GET_ENTITY_HEALTH(c.v) > 0) ENTITY::SET_ENTITY_HEALTH(c.v, 1000, Entity{}, FALSE, FALSE);
            }
        }
        // On the ground the game doesn't get to blow it up itself, for that takes everything off it: what it loses is counted here and made good, and when it would be at its end it burns first.
        if (!dead && g_set.joints && roofy(c) && !g_quiet && !c.burning && !c.smoulder && len(p - you) < 500.f && g_set.delay > 0 && g_set.dented && !g_set.broken) {
            const float has = float(ENTITY::GET_ENTITY_HEALTH(c.v));
            if (t > c.deaf + 0.4 && has < 999.f && standing(c) && brigadeComes(p)) {
                // Only what weapons do counts: pushing a car along on the taxiway wore an airliner down as well, until it burnt for no reason one could see.
                const bool byPed = (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(c.v) & 0xFF) != 0, byCar = (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE(c.v) & 0xFF) != 0, byThing = (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_OBJECT(c.v) & 0xFF) != 0;
                // Somebody who walks into it, or stands squeezed against it, takes some off it every frame too, as that person's doing or as nobody's: so there has to be a shot, a blast or a fire as well.
                const float round = 0.55f * std::max(c.length, c.span) + 2.f;
                const bool weapon = t < g_fired + 1.5 || 1000.f - has >= 40.f || (FIRE::IS_EXPLOSION_IN_SPHERE(-1, p, round) & 0xFF) || (vh::invoke<uint32_t>(0x30BEE7EB3EAC1A43ull, p, round, FALSE, FALSE) & 0xFF) || (vh::invoke<uint32_t>(0x788D286139AD02CFull, p, round, FALSE) & 0xFF)
                    || (FIRE::IS_ENTITY_ON_FIRE(c.v) & 0xFF) || FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(p, 0.4f * c.length) > 0;
                const bool shot = weapon && (byPed || !(byCar || byThing));  // (a blast nobody owns: none of the three)
                ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(c.v);
#ifdef LAB
                static double toldWorn = 0;
                if (t > toldWorn + 0.25) {
                    toldWorn = t;
                    static std::vector<Entity> near2(1024);
                    float ped = 999, car = 999;
                    int n2 = std::min(1024, worldGetAll(VH_WORLD_PEDS, near2.data(), 1024));
                    for (int i = 0; i < n2; ++i) ped = std::min(ped, len(pos(near2[size_t(i)]) - p));
                    n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, near2.data(), 1024));
                    for (int i = 0; i < n2; ++i) if (!same(near2[size_t(i)], c.v)) car = std::min(car, len(pos(near2[size_t(i)]) - p));
                    logf("worn: %.0f lost, by a person %d, a vehicle %d, a thing %d; %.0f m long at %.0f %.0f %.1f; engine %.2f tank %.2f body %.2f; a weapon's %d; nearest person %.0f m, vehicle %.0f m; on fire %d", 1000.f - has, byPed, byCar, byThing, c.length, p.x, p.y, p.z, VEHICLE::GET_VEHICLE_ENGINE_HEALTH(c.v), VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(c.v), VEHICLE::GET_VEHICLE_BODY_HEALTH(c.v), weapon, ped, car, int(FIRE::IS_ENTITY_ON_FIRE(c.v) & 0xFF));
                }
#endif
                if (shot) c.hp -= 1000.f - has;
                else if (t > c.bumped) c.bumped = t + 5, logf("bumped: %.0f m long, %.0f lost, at %.0f %.0f: doesn't count", c.length, 1000.f - has, p.x, p.y);
                ENTITY::SET_ENTITY_HEALTH(c.v, 1000, Entity{}, FALSE, FALSE), VEHICLE::SET_VEHICLE_ENGINE_HEALTH(c.v, 1.f), VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(c.v, 1.f);
                if (c.hp <= 0) {
                    logf("shot to its end: it burns first");
                    c.burning = true, begin(c, c.vel, false, true, rnd(-0.08f, 0.2f) * c.length);
                    continue;
                }
            }
        }
        const Vector3 was = c.past.front().v;
        // It's about to come down hard near you: the blocks of ground are looked for now already, that takes up to a second.
        if (!dead && !distant && !c.heli && v.z < -0.6f * g_set.impactKmh / 3.6f && g_set.crater && c.length > 12 && len(p - you) < 600.f) {
            static double scouted = -1e9;
            if (t > scouted + 6 && p.z - ground(p, nullptr, c.v, true) < 12.f - 2.5f * v.z) scouted = t, wreck::scout();
        }
        bool hit = false;
        if (!dead && !distant && c.past.size() > 2) {  // what the ground, or a wall, took of its speed in the last 0.2 s
            const float sink = v.z - was.z, flat = std::hypot(was.x, was.y) - std::hypot(v.x, v.y), most = g_set.impactKmh / 3.6f;
            const bool low = was.z < -most && p.z - ground(p, nullptr, c.v, true) < 0.3f * c.length + 6.f;
            hit = low && sink > 0.2f * most && touches(c);
            // When the game stutters, the way made by the clock says it all but stopped (that blew aircraft up at take-off): its own speed must be gone as well.
            const float lost = c.past.front().says - says;
            if (!hit && flat > 2.f * most && lost > 1.6f * most) hit = (ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(c.v) & 0xFF) || touches(c);
            if (hit) logf("hit: it sank at %.0f km/h and the ground took %.0f of it; %.0f km/h of its way lost, %.0f of its speed", -was.z * 3.6f, sink * 3.6f, flat * 3.6f, lost * 3.6f);
#ifdef LAB
            else if (flat > 2.f * most) logf("no hit: %.0f km/h of its way lost, but only %.0f of its speed", flat * 3.6f, lost * 3.6f);
#endif
        }
        // Blown up at once where it stands (another one went off next to it): that's no fall, its openings come one after the other as with any other on the ground.
        if (dead && !g_quiet && !c.burning && !c.smoulder && len(was) < 15.f && standing(c) && roofy(c) && g_set.delay > 0 && g_set.dented && !g_set.broken) {
            logf("blown up where it stood: it burns first");
            c.burning = true, begin(c, c.vel, false, true, rnd(-0.08f, 0.2f) * c.length);
            continue;
        }
        if ((dead || hit) && !g_quiet && !c.burning && !c.smoulder) {
            // The game's own explosion (EXPLODE_VEHICLE, or one the game had blown up) loads the aircraft's models anew while ours are drawn, and the graphics card was reset
            // a few seconds later: 11 resets of 11 came after one, none in 33 crashes without. So whatever gets openings is burnt out, never blown up. Others: up to 250 km/h.
            const bool ours = g_set.dented && !g_set.broken && roofy(c);
            c.alive = false, begin(c, was, dead, !c.heli && (ours || (!dead && len(was) < 70.f)));
        }
    }
}
void go() {
    const double t = now();
    static double noWreck = 0;
    if (t > noWreck) {  // a wreck that's gone (somebody went far away): its fires go with it
        noWreck = t + 0.5;
        for (Crash& c : g_crashes) if (!c.plain && !c.putOut && !ENTITY::DOES_ENTITY_EXIST(c.v)) {
            c.putOut = true;
            for (Loop& l : c.loops) l.until = std::min(l.until, t + rnd(0.f, 2.f));
        }
    }
    looseParts();
    const double t1 = now();
    heavy();
    const double t2 = now();
    if (g_cut & 4096) for (const Crash& c : g_crashes) GRAPHICS::REMOVE_PARTICLE_FX_IN_RANGE(c.at, 150.f);  // tests: a clear sight of the wreck, the game's own effects gone too
    for (Crash& c : g_crashes) {
        std::vector<std::function<void()>> due;
        for (size_t i = 0; i < c.events.size();)
            if (c.events[i].at <= t) due.push_back(std::move(c.events[i].what)), c.events.erase(c.events.begin() + ptrdiff_t(i));
            else ++i;
        for (auto& f : due) {
#ifdef LAB
            const double s = now();
            const int r = g_rays;
#endif
            f();
#ifdef LAB
            if (g_frames && now() - s > 0.006) logf("frame: one thing that was due took %.0f ms, %d rays (%s)", (now() - s) * 1000, g_rays - r, f.target_type().name() + std::max(0, int(strlen(f.target_type().name())) - 60));
#endif
        }
        if (g_frames && &c == &g_crashes.front() && t2 - t > 0.006) logf("frame: loose parts %.0f ms, heavy %.0f ms", (t1 - t) * 1000, (t2 - t1) * 1000);
        if (t < c.lightUntil) {
            const float k = float((c.lightUntil - t) / 1.6);
            GRAPHICS::DRAW_LIGHT_WITH_RANGE(c.at + V(0, 0, 14.f * c.s), 255, 150, 60, 160.f * c.s + 20.f, 1400.f * k * k);
        }
        if (c.air && !c.grounded) {  // it falls: it's down when it stops, or is as low as it is thick
            const bool there = ENTITY::DOES_ENTITY_EXIST(c.v);
            const Vector3 p = there ? pos(c.v) : c.at;
            const float sp = c.lastAt > 0 && g_played > c.lastAt ? len(p - c.last) / float(g_played - c.lastAt) : 0, up = p.z - ground(p, nullptr, c.v);
            const bool hangs = g_airFix && there && up > 8.f + 0.3f * c.length && up < 400.f;
            if (sp > 1.f || t - c.t0 < 1 || hangs) c.still = 0;
            else if (c.still == 0) c.still = t;  // it lies on something
            if (there && (up < 3.f + 0.09f * c.length || t - c.t0 > 40 || (c.still > 0 && t - c.still > 1))) {
                c.at = p, c.speed = std::max(12.f, std::min(sp, 150.f));
                onGround(c);
            } else if (!there) c.grounded = true;
            c.last = p, c.lastAt = g_played;
        }
        for (Loop& l : c.loops)
            if (l.lick > 0 && t > l.next && l.until > t) {  // flames that shoot up in bursts, now high, now low: the game has no way to make them faster
                const float k = rnd(0.f, 1.f);
                GRAPHICS::SET_PARTICLE_FX_LOOPED_SCALE(l.h, l.lick * (l.inside ? 0.8f + 0.3f * k : 0.75f + 0.85f * k * k)), l.next = t + rnd(0.05f, 0.11f);
            }
        for (size_t i = 0; i < c.loops.size();)
            if (c.loops[i].until <= t) {
                fx::stop(c.loops[i].h, false);
                c.loops.erase(c.loops.begin() + ptrdiff_t(i));
            } else ++i;
    }
    while (!g_crashes.empty()) {
        Crash& c = g_crashes.front();
        if (!c.events.empty() || c.throwing || !c.loops.empty() || (c.air && !c.grounded) || t < c.lightUntil) break;
        letGo(c);
        g_crashes.pop_front();
    }
}
void leaveSeats();
void stopAll() {
    leaveSeats();
    for (Crash& c : g_crashes) {
        for (auto& l : c.loops) fx::stop(l.h, true);
        for (int h : c.trail) fx::stop(h, true);
        sweep(c);
    }
    g_crashes.clear();
}

std::vector<Entity> g_held;  // tests
// What's on a vehicle: the game's own list of its parts, its paint among them.
std::vector<uint32_t> itemsOn(const Entity& v) {
    std::vector<uint32_t> out;
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(0xA94B764BC661FD57ull, v, reinterpret_cast<Any>(buf));
    uint64_t n = 0;
    if (!buf[0] || !wreck::peek(buf[0] + 0x10, &n, 8) || n == 0 || n > 1024) return out;
    out.resize(size_t(n));
    if (!wreck::peek(buf[0] + 0x28, out.data(), size_t(n) * 4)) out.clear();
    return out;
}
uint64_t partsOf(const Entity& v) {  // where the game keeps everything that's on a vehicle
    const uint64_t o = objectOf(v);
    const uint32_t id = o ? wreck::at<uint32_t>(o + 0x9C) : 0;
    if (!id) return 0;
    __try { return reinterpret_cast<uint64_t(__fastcall*)(uint32_t)>(wreck::base() + 0x04E68150)(id); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
std::vector<uint32_t> paintOn(const Entity& v) {
    std::vector<uint32_t> out;
    const uint64_t m = partsOf(v);
    const uint32_t n = m ? wreck::at<uint32_t>(m + 0x304) : 0;
    const uint64_t l = m ? wreck::ptr(m + 0x308) : 0;
    for (uint32_t i = 0; i < n && n < 1024; ++i) out.push_back(wreck::at<uint32_t>(wreck::ptr(l + 8 * i) + 0x20));
    return out;
}
void dressLike(const Entity& v, const std::vector<uint32_t>& items) {  // what's different comes off, what's missing goes on
    const std::vector<uint32_t> has = itemsOn(v);
    for (uint32_t h : has) if (h && std::find(items.begin(), items.end(), h) == items.end()) vh::invoke<void>(0xBAF45734DD937C4Eull, v, uint64_t(h));
    for (uint32_t h : items) if (h && std::find(has.begin(), has.end(), h) == has.end()) vh::invoke<void>(0xF8D9720AB9633C40ull, v, uint64_t(h), uint64_t(0));
}
#include "brigade.h"
#include "seats.h"
#include "menu.h"
void addPart(const Entity& v, uint32_t item) {  // the game's own way of putting a part on, also one this version of the vehicle doesn't list
    __try {
        static const uint8_t kStart[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58, 0x04, 0x00, 0x00, 0x48, 0x89, 0xCE};
        const uint64_t f = wreck::base() + 0x03D1E560, to = partsOf(v), cat = wreck::ptr(wreck::base() + 0x0AB83EB8), db = wreck::ptr(wreck::base() + 0x0AB83EC0);
        if (!to || memcmp(reinterpret_cast<const void*>(f), kStart, sizeof kStart) != 0 || !cat || !db) return;
        const uint32_t n = wreck::at<uint32_t>(cat + 0x14);
        const uint32_t* l = reinterpret_cast<const uint32_t*>(wreck::ptr(cat + 0x18));
        for (uint32_t i = 0; i < n && n < 262144; ++i) {
            if (!l[i] || *reinterpret_cast<const uint8_t*>(db + l[i] + 0x19) != 1 || *reinterpret_cast<const uint32_t*>(db + l[i] + 0x20) != item) continue;
            reinterpret_cast<void(__fastcall*)(uint64_t, uint64_t, uint32_t, uint8_t)>(f)(to, db + l[i], 0, 1);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void paintLike(const Entity& v, bool care) {  // the green of the airport's station: what every one of them has there and one fresh from the game hasn't, and the other way round
    static const uint32_t kOff[2][21] = {{0x11682522, 0x4AB71456, 0x52B87144, 0x642A68CA, 0x65BFE5E1, 0x6DEE263B, 0x94DD81F3, 0xB5BD6B32, 0xC451444E, 0xDE2F9A81, 0xF54092FD}, {0x02D41A6B, 0x11682522, 0x1363BEE4, 0x1E8FF77C, 0x4CC73B1C, 0x642A68CA, 0x67D53B08, 0x7607D92B, 0x87DF3C39, 0x8E878567, 0x9F1B818E, 0xBCAE4D03, 0xBEECEB6E, 0xD24943B1, 0xDE2F9A81, 0xE04DB9F2, 0xE07E9B46, 0xE2C8C412, 0xF57EAB20, 0xF6F10845, 0xF95B2EB3}};
    static const uint32_t kOn[2][16] = {{0x186A94CC, 0x191948E6, 0x56DFECD0, 0x642D30A9, 0x6FDFBF3F, 0x939111CD, 0xC3F51C6F, 0xC924C733, 0xDC0EB309, 0xF33FD98E, 0xFB76CEB1}, {0x07446F7B, 0x1B246F88, 0x3FEE5791, 0x5EFDCEED, 0x6EA87D37, 0x6FDFBF3F, 0x8A50B79B, 0x9E57E129, 0xA7EAE4B2, 0xBA7BD806, 0xBE2AB100, 0xC3A8A3FB, 0xF124D5AA, 0xF33FD98E, 0xF5AD699F, 0xFB76CEB1}};
    for (uint32_t h : paintOn(v)) if (h && std::find(std::begin(kOff[care]), std::end(kOff[care]), h) != std::end(kOff[care])) vh::invoke<void>(0xBAF45734DD937C4Eull, v, uint64_t(h));
    const std::vector<uint32_t> has = paintOn(v);
    for (uint32_t h : kOn[care]) if (h && std::find(has.begin(), has.end(), h) == has.end()) addPart(v, h);
}


#ifdef LAB
std::vector<int> g_lab;
Vehicle g_flown{};
float g_pop = 0;  // tests: the one flown last is blown up by the game when it's as low as that
void popFlown() {
    if (g_pop <= 0 || !ENTITY::DOES_ENTITY_EXIST(g_flown) || pos(g_flown).z > g_pop) return;
    VEHICLE::EXPLODE_VEHICLE(g_flown, TRUE, FALSE, Entity{});
    logf("popped at %.0f %.0f, %.0f km/h", pos(g_flown).x, pos(g_flown).y, 3.6f * ENTITY::GET_ENTITY_SPEED(g_flown));
    g_flown = Vehicle{};
}
void labLine(const std::string& l) {
    std::istringstream s(l);
    std::string c, n;
    float x = 0, y = 0, z = 0, k = 1;
    s >> c;
    if (c == "loop" || c == "once") {
        s >> n >> x >> y >> z >> k;
        if (c == "once") fx::once(n.c_str(), V(x, y, z), k), logf("once %s", n.c_str());
        else { float p = 0, q = 0, r = 0; s >> p >> q >> r; const int h = fx::loop(n.c_str(), V(x, y, z), k, V(p, q, r)); g_lab.push_back(h); logf("loop %s: %d", n.c_str(), h); }
    } else if (c == "clear") {
        for (int h : g_lab) fx::stop(h, true);
        g_lab.clear();
    } else if (c == "boom") {  // boom TYPE X Y Z SCALE
        int t = 0;
        s >> t >> x >> y >> z >> k;
        FIRE::ADD_EXPLOSION(V(x, y, z), t, k, TRUE, FALSE, 1.f);
    } else if (c == "stop") stopAll();
    else if (c == "bend") {  // bend X Y Z R SEED: the aircraft near it bent and broken, without any explosion
        s >> x >> y >> z >> k; float sd = 1; s >> sd >> wreck::g_viewKind;
        for (Craft& f : g_craft) if (len(pos(f.v) - V(x, y, z)) < k) breakUp(f.v, f.span, f.length, f.front, f.back, f.bottom, f.heli, sd);
    }
    else if (c == "unbend") wreck::releaseAll();
    else if (c == "node") {  // node X Y Z FLAGS FLOAT: the nearest place on a road, and which way it goes
        int k2 = 0; float far2 = 3; s >> x >> y >> z >> k2 >> far2;
        alignas(16) float at[16] = {}, h[4] = {}, h2[4] = {}, l2[4] = {}, at2[16] = {};
        const BOOL ok = PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(V(x, y, z), reinterpret_cast<Any>(at), reinterpret_cast<Any>(h), k2, far2, 0);
        const int id = PATHFIND::GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING(V(x, y, z), 1, reinterpret_cast<Any>(h2), reinterpret_cast<Any>(l2), k2, far2, 0);
        const BOOL good = PATHFIND::IS_VEHICLE_NODE_ID_VALID(id);
        if (good & 0xFF) PATHFIND::GET_VEHICLE_NODE_POSITION(id, reinterpret_cast<Any>(at2));
        logf("node %d %.0f: %d at %.1f %.1f %.1f %.1f %.1f heading %.2f; id %X valid %d at %.1f %.1f %.1f %.1f %.1f heading %.2f, off %d, gps %d; on a road %d", k2, far2, int(ok), at[0], at[1], at[2], at[3], at[4], h[0], id, int(good), at2[0], at2[1], at2[2], at2[3], at2[4], h2[0],
             (good & 0xFF) ? PATHFIND::GET_VEHICLE_NODE_IS_SWITCHED_OFF(id) : -1, (good & 0xFF) ? int(PATHFIND::GET_VEHICLE_NODE_IS_GPS_ALLOWED(id)) : -1, int(PATHFIND::IS_POINT_ON_ROAD(V(x, y, z), Entity{})));
    }
    else if (c == "route") {  // route X Y Z X Y Z: a route by road from one to the other, and how long it takes
        float a2 = 0, b2 = 0, c2 = 0; s >> x >> y >> z >> a2 >> b2 >> c2;
        const int id = PATHFIND::_SIMULATED_ROUTE_CREATE(V(x, y, z), V(a2, b2, c2));
        const double t0 = now();
        while (now() < t0 + 4 && !(PATHFIND::SIMULATED_ROUTE_IS_LOADED(id) & 0xFF)) WAIT(0);
        logf("route %d: loaded %d after %.1f s, %.1f", id, int(PATHFIND::SIMULATED_ROUTE_IS_LOADED(id)), now() - t0, PATHFIND::SIMULATED_ROUTE_GET_ETA(id));
        PATHFIND::_SIMULATED_ROUTE_DELETE(id);
    }
    else if (c == "cars") {  // cars X Y R [MODEL]: which vehicles are there
        std::string m; s >> x >> y >> z >> m;
        const uint64_t want = m.empty() ? 0 : std::strtoull(m.c_str(), nullptr, 16);
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        int k3 = 0;
        for (int i = 0; i < n2; ++i) { const Vector3 p = pos(all[size_t(i)]); const uint64_t mm = modelOf(all[size_t(i)]); if (std::hypot(p.x - x, p.y - y) < z && (!want || mm == want)) ++k3, logf("car %016llX at %.1f %.1f %.1f speed %.1f", (unsigned long long)mm, p.x, p.y, p.z, ENTITY::GET_ENTITY_SPEED(all[size_t(i)])); }
        logf("cars: %d of %d", k3, n2);
    }
    else if (c == "items") {  // items X Y R MODEL: what parts are on those vehicles
        std::string m; s >> x >> y >> z >> m;
        const uint64_t want = std::strtoull(m.c_str(), nullptr, 16);
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) {
            const Entity e = all[size_t(i)];
            const Vector3 p = pos(e);
            if (modelOf(e) != want || std::hypot(p.x - x, p.y - y) > z) continue;
            std::string l;
            for (uint32_t h : itemsOn(e)) { char b[12]; snprintf(b, sizeof b, " %08X", h); l += b; }
            logf("items at %.2f %.2f %.2f heading %.3f:%s", p.x, p.y, p.z, ENTITY::GET_ENTITY_HEADING(e), l.c_str());
        }
    }
    else if (c == "fit") {  // fit X Y R MODEL ITEM...: those parts on
        std::string m, it; s >> x >> y >> z >> m;
        const uint64_t want = std::strtoull(m.c_str(), nullptr, 16);
        std::vector<uint32_t> items;
        while (s >> it) items.push_back(uint32_t(std::strtoul(it.c_str(), nullptr, 16)));
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) if (modelOf(all[size_t(i)]) == want && std::hypot(pos(all[size_t(i)]).x - x, pos(all[size_t(i)]).y - y) < z) dressLike(all[size_t(i)], items), logf("fitted");
    }
    else if (c == "keep") {  // hold X Y R MODEL: they're the plugin's now
        if (!g_held.empty()) g_held.clear();
        std::string m; s >> x >> y >> z >> m;
        const uint64_t want = std::strtoull(m.c_str(), nullptr, 16);
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) {
            Entity& e = all[size_t(i)];
            const Vector3 p = pos(e);
            if (modelOf(e) != want || std::hypot(p.x - x, p.y - y) > z) continue;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE), ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(e, TRUE);
            g_held.push_back(e);
        }
        logf("hold: %zu", g_held.size());
    }
    else if (c == "kept") for (const Entity& e : g_held) { const Vector3 p = pos(e); logf("held: there %d at %.0f %.0f %.1f speed %.1f health %d", int(ENTITY::DOES_ENTITY_EXIST(e) & 0xFF), p.x, p.y, p.z, ENTITY::GET_ENTITY_SPEED(e), int(ENTITY::GET_ENTITY_HEALTH(e))); }
    else if (c == "drive") {  // drive I X Y Z SPEED HOW: the i-th of them there; 0 over the navmesh, 1 by road, 2 straight
        size_t i = 0; float speed = 30; int how = 0; s >> i >> x >> y >> z >> speed >> how;
        if (i < g_held.size() && ENTITY::DOES_ENTITY_EXIST(g_held[i])) {
            const Entity v = g_held[i];
            Entity who = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
            if (!(who.a || who.b)) {
                const Vector3 p = pos(v);
                if (!makePed(0x49CBEA11ECC603FCull, V(p.x, p.y, p.z + 1.5f), 0, &who)) { logf("drive: no driver"); return; }
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(who, TRUE, TRUE), PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(who, TRUE), PED::SET_PED_INTO_VEHICLE(who, v, -1);
            }
            VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE), siren(v, TRUE), PED::SET_DRIVER_ABILITY(who, 1.f);
            if (how == 0) TASK::TASK_VEHICLE_GOTO_NAVMESH(who, v, V(x, y, z), speed, kHurry, 6.f);
            else TASK::TASK_VEHICLE_DRIVE_TO_COORD(who, v, V(x, y, z), speed, 0, Hash(kEngine), how == 1 ? kHurry : how == 2 ? kHurry | 16777216 : how, 6.f, -1.f);
        }
    }
    else if (c == "who") {  // who I: the driver of the i-th of them
        size_t i = 0; s >> i;
        if (i < g_held.size()) {
            const Entity v = g_held[i], d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
            const Vector3 p = pos(v), q = (d.a || d.b) ? pos(d) : p;
            logf("who %zu: driver %d alive %d at %.1f %.1f %.1f, on wheels %d, static %d, frozen-collision %d, doors locked %d, heading %.2f", i, int(d.a || d.b), (d.a || d.b) ? int(ENTITY::GET_ENTITY_HEALTH(d)) : -1, q.x, q.y, q.z,
                 int(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v) & 0xFF), int(ENTITY::IS_ENTITY_STATIC(v) & 0xFF), int(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(v) & 0xFF), int(VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v)), ENTITY::GET_ENTITY_HEADING(v));
        }
    }
    else if (c == "push") { size_t i = 0; float k = 0; s >> i >> k; if (i < g_held.size()) VEHICLE::SET_VEHICLE_FORWARD_SPEED(g_held[i], k, FALSE); }
    else if (c == "survey") {  // survey R: where one can drive round here, on a grid of 32 m; survey 0 FILE: written down
        s >> x; std::string file; s >> file;
        static std::map<std::pair<int, int>, std::pair<float, int>> g;  // height, ways to E N NE NW
        if (x > 0) {
            const Vector3 p = pos(me());
            const int n = int(x / 32.f);
            std::map<std::pair<int, int>, Vector3> here;
            for (int i = -n; i <= n; ++i) for (int j = -n; j <= n; ++j) {
                const int gx = int(std::lround(p.x / 32.f)) + i, gy = int(std::lround(p.y / 32.f)) + j;
                Vector3 q = V(32.f * float(gx), 32.f * float(gy), 6.f);
                bool wet = false;
                q.z = ground(q, &wet);
                if (!wet && q.z > 1.f && q.z < 14.f) here[{gx, gy}] = q;
            }
            for (const auto& [k, q] : here) {
                auto& e = g[k];
                e.first = q.z;
                if (x < 200) e.second = 0;
                int b = 0;
                static const int kTo[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
                for (const auto& t : kTo) { const auto o = here.find({k.first + t[0], k.second + t[1]}); if (o != here.end() && openWay(q, o->second, 1 | 2 | 16 | 256)) e.second |= 1 << b; ++b; }
            }
            logf("survey: %zu here, %zu in all", here.size(), g.size());
        } else if (FILE* f = fopen(file.c_str(), "w")) {
            for (const auto& [k, e] : g) fprintf(f, "%d %d %.1f %d\n", k.first, k.second, e.first, e.second);
            fclose(f), logf("survey: written");
        }
    }
    else if (c == "paint") {  // paint X Y R MODEL: the whole of what is on it
        std::string m; s >> x >> y >> z >> m;
        const uint64_t want = std::strtoull(m.c_str(), nullptr, 16);
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) {
            const Entity e = all[size_t(i)];
            const Vector3 p = pos(e);
            if (modelOf(e) != want || std::hypot(p.x - x, p.y - y) > z) continue;
            std::string l;
            for (uint32_t h : paintOn(e)) { char b[12]; snprintf(b, sizeof b, " %08X", h); l += b; }
            if (FILE* f = fopen((g_dir + "paint.txt").c_str(), "a")) fprintf(f, "%s %.1f %.1f%s\n", m.c_str(), p.x, p.y, l.c_str()), fclose(f);
        }
    }
    else if (c == "dress") {  // dress X Y R 0|1: the station's paint on what stands there
        int care = 0; s >> x >> y >> z >> care;
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) if (modelOf(all[size_t(i)]) == (care ? kAmbulance : kEngine) && std::hypot(pos(all[size_t(i)]).x - x, pos(all[size_t(i)]).y - y) < z) paintLike(all[size_t(i)], care != 0), logf("dressed");
    }
    else if (c == "nocars") {  // nocars X Y R MODEL: those away
        std::string m; s >> x >> y >> z >> m;
        const uint64_t want = std::strtoull(m.c_str(), nullptr, 16);
        std::vector<Entity> all(1024);
        const int n2 = std::min(1024, worldGetAll(VH_WORLD_VEHICLES, all.data(), 1024));
        for (int i = 0; i < n2; ++i) { Entity& e = all[size_t(i)]; const Vector3 p = pos(e); if (modelOf(e) == want && std::hypot(p.x - x, p.y - y) < z) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE), ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e)); }
    }
    else if (c == "pool") {  // pool NAME CLEAR: how many flames the game can have at once
        std::string n; int clear = 0; s >> n >> clear;
        if (clear) GRAPHICS::REMOVE_PARTICLE_FX_IN_RANGE(pos(me()), 9000.f);
        std::vector<int> h;
        for (int i = 0; i < 3000; ++i) { const int k = fx::loop(n.c_str(), pos(me()) + V(float(i % 40) * 3.f, float(i / 40) * 3.f, -30.f), 0.1f); if (k <= 0) break; h.push_back(k); }
        logf("pool: %zu more of %s%s", h.size(), n.c_str(), clear ? ", all others cleared" : "");
        for (int k : h) fx::stop(k, true);
    }
    else if (c == "seats") {  // seats X0 X1 Y0 Y1 Z STEP: how high what's under each place in the cabin of the aircraft next to you is, looked at from Z; into seats.txt
        float x0, x1, y0, y1, zz, step; s >> x0 >> x1 >> y0 >> y1 >> zz >> step;
        const Craft* f = nullptr;
        for (const Craft& q : g_craft) if (ENTITY::DOES_ENTITY_EXIST(q.v) && q.length > 40 && (!f || len(pos(q.v) - pos(me())) < len(pos(f->v) - pos(me())))) f = &q;
        if (!f) { logf("seats: no airliner"); return; }
        const Entity v = f->v;
        FILE* o = fopen((g_dir + "seats.txt").c_str(), "w");
        const Vector3 org = pos(v), ex = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(1, 0, 0)) - org, ey = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, 1, 0)) - org, ez = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(0, 0, 1)) - org;
        const auto w = [&](float x, float y, float z) { return org + ex * x + ey * y + ez * z; };
        int n = 0;
        for (float y = y0; y <= y1; y += step) {
            for (float x = x0; x <= x1; x += step) {
                alignas(16) uint32_t hit[4] = {}, ent[4] = {};
                alignas(16) float end[4] = {}, nn[4] = {};
                float z = -99;
                const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(w(x, y, zz), w(x, y, zz - 4), 511, Entity{}, 7);
                if (h && vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(nn), reinterpret_cast<uint64_t>(ent), FALSE) == 2 && (hit[0] & 0xFF)) { const Vector3 d = V(end[0], end[1], end[2]) - org; z = d.x * ez.x + d.y * ez.y + d.z * ez.z; }
                fprintf(o, "%.2f ", z);
                if (++n % 250 == 0) WAIT(0);
            }
            fprintf(o, "\n");
        }
        fclose(o), logf("seats: done, %d looks", n);
    }
    else if (c == "sit") { s >> g_sit[0] >> g_sit[1] >> g_sit[2] >> g_sit[3] >> std::hex >> g_sitHow >> std::dec; for (Sitter& q : g_sitters) TASK::CLEAR_PED_TASKS_IMMEDIATELY(q.who, FALSE, FALSE), sitDown(q, g_seated); }
    else if (c == "around") {  // who is near you, without those of ours
        static std::vector<Entity> all(1024);
        const int n = worldGetAll(VH_WORLD_PEDS, all.data(), int(all.size()));
        int near1 = 0, near2 = 0, mine = 0;
        for (int i = 0; i < n; ++i) { const Entity& e = all[size_t(i)]; if (same(e, me())) continue; if (ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) & 0xFF) { ++mine; continue; } const float d = len(pos(e) - pos(me())); near1 += d < 150; near2 += d < 400; }
        logf("around: %d within 150 m, %d within 400 m, %d of scripts, %d in all", near1, near2, mine, n);
    }
    else if (c == "sitx") { int k = 0; s >> k; for (Sitter& q : g_sitters) { ENTITY::SET_ENTITY_VISIBLE(q.who, k != 1); if (k == 2) TASK::CLEAR_PED_TASKS_IMMEDIATELY(q.who, FALSE, FALSE); } }
    else if (c == "probe") {  // what a look down through the aircraft nearest to you finds: how high, and whose that is
        Craft* f = nullptr;
        for (Craft& q : g_craft) if (ENTITY::DOES_ENTITY_EXIST(q.v) && (!f || len(pos(q.v) - pos(me())) < len(pos(f->v) - pos(me())))) f = &q;
        if (!f) { logf("probe: no aircraft"); return; }
        for (const Craft& q : g_craft) if (ENTITY::DOES_ENTITY_EXIST(q.v) && same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(q.v, -1), me())) f = const_cast<Craft*>(&q);
        logf("probe: %.0f m long at %.1f; the ground is %.2f from its middle, %.2f by rays alone; touches %d", f->length, f->p.z, ground(f->p, nullptr, f->v) - f->p.z, ground(f->p, nullptr, f->v, true) - f->p.z, touches(*f));
        for (float y : {-0.3f, -0.15f, 0.f, 0.15f, 0.3f}) for (float x : {0.f, 1.5f}) {
            const Vector3 a = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(f->v, V(x, y * f->length, 0));
            alignas(16) uint32_t hit[4] = {}; alignas(16) uint64_t ent[4] = {}; alignas(16) float end[4] = {}, n[4] = {};
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(a.x, a.y, a.z + 12), V(a.x, a.y, a.z - 400.f), 1, f->v, 7);
            const uint32_t r = h ? vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(n), reinterpret_cast<uint64_t>(ent), FALSE) : 0;
            Entity e{}; memcpy(&e, ent, sizeof e);
            logf("probe: at %.1f %.0f: %u %u, %.2f from its middle, of %llX %llX, model %llX", x, y * f->length, r, hit[0] & 0xFF, end[2] - f->p.z, (unsigned long long)ent[0], (unsigned long long)ent[1], (unsigned long long)((ent[0] || ent[1]) && ENTITY::DOES_ENTITY_EXIST(e) ? modelOf(e) : 0));
        }
    }
    else if (c == "ownscale") { s >> wreck::g_ownScale; }
    else if (c == "skip") { s >> wreck::g_skip[0] >> wreck::g_skip[1]; }
    else if (c == "boneless") { s >> wreck::g_boneless; }
    else if (c == "nose") {  // nose NAME SCALE X Y Z PITCH YAW (degrees, in the aircraft's own places), added; nose off
        static std::vector<int> lit;
        std::string nm; float k = 1, x1 = 0, y1 = 0, z1 = 0, up = 0, yw = 0;
        s >> nm;
        if (nm == "off") { for (int h : lit) fx::stop(h, true); lit.clear(); }
        else if (!g_crashes.empty()) {
            s >> k >> x1 >> y1 >> z1 >> up >> yw;
            const int h = fx::on(nm.c_str(), g_crashes.back().v, V(x1, y1, z1), k, V(up / 57.2958f, 0, yw / 57.2958f));
            lit.push_back(h), logf("nose: %d", h);
        }
    }
    else if (c == "refix") {  // refix BONE PHYS: fixed to the aircraft once more, their sitting left as it is
        int b = 0, soft = 0; s >> b >> soft;
        for (const Sitter& q : g_sitters) if (ENTITY::DOES_ENTITY_EXIST(q.who))
            ENTITY::ATTACH_ENTITY_TO_ENTITY(q.who, g_seated, b, V(q.seat.x + g_sit[0], q.seat.y + g_sit[1], q.seat.z + g_sit[2]), V(0, 0, 0), FALSE, soft & 1, soft & 2, soft & 4, 2);
        logf("refixed");
    }
    else if (c == "files") wreck::tellFiles();
    else if (c == "wreckat") { if (!g_crashes.empty()) { const Vector3 p = pos(g_crashes.back().v); logf("wreckat: %.1f %.1f %.1f", p.x, p.y, p.z); } }
    else if (c == "squares") {  // squares X Y: everything of the map's list over that place
        float x = 0, y = 0; s >> x >> y;
        const uint64_t list = wreck::ptr(wreck::base() + wreck::kMapList), first = wreck::ptr(list);
        const uint32_t size = wreck::at<uint32_t>(list + 8), n = wreck::at<uint32_t>(list + 0xC);
        int said = 0;
        for (uint32_t i = 0; i < n && said < 60; ++i) {
            const uint64_t e = first + uint64_t(i) * size, cls = wreck::ptr(e), d = wreck::ptr(e + 0x28);
            const uint64_t m = d ? wreck::ptr(d + 8) : 0;
            struct { float m[12]; float at[3]; int16_t sq[2]; } u{};
            float lo[3], hi[3];
            if (!m || !wreck::peek(d + 0x40, &u, sizeof u) || !wreck::peek(m + 0x30, lo, 12) || !wreck::peek(m + 0x40, hi, 12)) continue;
            const float o[3] = {u.at[0] + 32.f * u.sq[0], u.at[1] + 32.f * u.sq[1], u.at[2]};
            if (o[0] + lo[0] > x || o[0] + hi[0] < x || o[1] + lo[1] > y || o[1] + hi[1] < y) continue;
            ++said;
            logf("square %u: thing %llX, draw %llX, model %llX (its class %llX), %.0f x %.0f x %.1f m, top %.1f, at %.0f %.0f %.1f, turned %.3f", i, (unsigned long long)(cls - wreck::base()), (unsigned long long)d, (unsigned long long)m, (unsigned long long)(wreck::ptr(m) - wreck::base()), hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], o[2] + hi[2], o[0], o[1], o[2], std::fabs(u.m[0] - 1) + std::fabs(u.m[5] - 1));
        }
        logf("squares: %d of %u", said, n);
    }
    else if (c == "frames") s >> g_frames;
    else if (c == "throws") s >> g_throwGap >> g_throwShare;
    else if (c == "blow") { bool any = false; for (Craft& q : g_craft) if (same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(q.v, -1), me())) any = true, VEHICLE::EXPLODE_VEHICLE(q.v, TRUE, FALSE, me()); if (!any) logf("blow: none"); }
    else if (c == "sitters") {
        float most = 0; int off = 0, there = 0, held = 0;
        for (const Sitter& q : g_sitters) if (ENTITY::DOES_ENTITY_EXIST(q.who)) {
            const float d = len(pos(q.who) - ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(g_seated, V(q.seat.x, q.seat.y, q.seat.z)));
            most = std::max(most, d), off += d > 2.f, ++there, held += (ENTITY::IS_ENTITY_ATTACHED(q.who) & 0xFF) != 0;
        }
        logf("sitters: %d there, %d attached, %d off their seat, the farthest %.1f m", there, held, off, most);
    }
    else if (c == "glass") { if (!g_crashes.empty()) if (const wreck::Shape* q = wreck::planOf(g_crashes.back().v)) logf("glass: %.2f %.2f %.2f, r %.2f, zc %.2f, nose %.2f", q->glass.x, q->glass.y, q->glass.z, q->r, q->zc, q->hi.y); }
    else if (c == "keepfar") { s >> wreck::g_keepFar; }
    else if (c == "hitheld") {  // hitheld LONG FROZEN: a rocket into the middle of the first of the traffic's that long (and held), near you
        float most = 0; int held = 1; s >> most >> held;
        for (const Craft& q : g_craft) if (q.alive && !q.burning && !q.heli && q.length > most && (held ? q.frozen && !q.over : std::hypot(q.vel.x, q.vel.y) > 5 && q.p.z < 20) && len(q.p - pos(me())) < 900) {
            const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(q.v, V(2.4f, 11.1f, 0.5f));
            FIRE::ADD_OWNED_EXPLOSION(me(), w, 4, 1.f, TRUE, FALSE, 1.f);
            const float hd = ENTITY::GET_ENTITY_HEADING(q.v);
            logf("held one hit: %.1f %.1f %.1f heading %.3f glide %.1f vel %.1f", q.p.x, q.p.y, q.p.z, hd, q.glide, len(q.vel)); g_follow = q.v; break;
        }
    }
    else if (c == "airhit") {  // airhit HOW: the traffic's first one that flies near you; 0 only say, 1 a rocket at the nose, 2 the middle, 3 it's made ours, 4 its front leg off, 5 invincible
        int how = 0; s >> how;
        for (const Craft& q : g_craft) if (q.alive && !q.burning && !q.heli && q.length > 25 && len(q.vel) > 25 && len(q.p - pos(me())) < 480 && !same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(q.v, -1), me()) && q.p.z - ground(q.p, nullptr, q.v) > 8.f + 0.3f * q.length) {
            const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(q.v, how == 1 ? V(0.3f, 0.93f * q.front, 0.3f * q.bottom) : V(0.5f, 0.42f * q.front, 0.7f * q.bottom));
            logf("airhit %d: %.0f m long at %.0f %.0f %.0f, %.0f km/h, %.0f m from you", how, q.length, q.p.x, q.p.y, q.p.z, len(q.vel) * 3.6f, len(q.p - pos(me())));
            if (how == 1 || how == 2) FIRE::ADD_OWNED_EXPLOSION(me(), w, 4, 1.f, TRUE, FALSE, 1.f);
            if (how == 3) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(q.v, TRUE, TRUE);
            if (how == 4) if (const int b = boneOf(q, "gear_f"); b > 0) partOff(objectOf(q.v), b);
            if (how == 5) ENTITY::SET_ENTITY_INVINCIBLE(q.v, TRUE);
            g_follow = q.v, g_followTill = now() + 25;
            break;
        }
    }
    else if (c == "again") {  // again HOW: at the one followed
        int how = 2; s >> how;
        for (const Craft& q : g_craft) if (same(q.v, g_follow)) FIRE::ADD_OWNED_EXPLOSION(me(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(q.v, V(0.5f, 0.42f * q.front, 0.7f * q.bottom)), 4, 1.f, TRUE, FALSE, 1.f);
    }
    else if (c == "airfix") s >> g_airFix;
    else if (c == "airhold") s >> g_airHold;
    else if (c == "airown") g_follow = g_flown, g_followTill = now() + 25;
    else if (c == "overhit") {  // overhit HOW: the one going round; 0 its health gone, 1 a rocket in the middle, 2 at a wing's root
        s >> x;
        for (Craft& q : g_craft) if (q.over && q.alive) {
            g_follow = q.v, g_followTill = now() + 25;
            logf("overhit %d at %.0f %.0f %.0f", int(x), q.p.x, q.p.y, q.p.z);
            if (x < 0.5f) {  // shot at from below until it has had enough
                ENTITY::SET_ENTITY_INVINCIBLE(q.v, FALSE);
                unsigned gun = 0;
                s >> std::hex >> gun >> std::dec;
                for (int i = 0; i < 60; ++i) {
                    const Vector3 to = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(q.v, V(0, 4 + 0.05f * i, 0));
                    MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(to + V(30, 0, -5), to + V(0, 0, -0.5f), 150, TRUE, gun, me(), TRUE, 2000.f, FALSE);
                }
            }
            else rocket(q, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(q.v, x > 1.5f ? V(0.2f * q.span, 0, -1) : V(0.5f, 9, -2)));
            break;
        }
    }
    else if (c == "airstop") ENTITY::FREEZE_ENTITY_POSITION(g_follow, TRUE), WAIT(500), ENTITY::FREEZE_ENTITY_POSITION(g_follow, FALSE), logf("airstop");  // it stops there, as the traffic's did
    else if (c == "pilots") {
        for (const Craft& q : g_craft) if (q.alive && std::hypot(q.vel.x, q.vel.y) > 3) { const float w = std::hypot(q.vel.x, q.vel.y); logf("rolls: %.1f %.1f %.1f, way %.3f %.3f, %.0f km/h, %.0f m", q.p.x, q.p.y, q.p.z, q.vel.x / w, q.vel.y / w, w * 3.6f, q.length); }
        for (const Craft& q : g_craft) {
            const Entity w = VEHICLE::GET_PED_IN_VEHICLE_SEAT(q.v, -1);
            logf("pilots: %.0f x %.0f m at %.0f %.0f %.0f, %.0f km/h: %s, stop %.0f%s%s, %.0f m from you", q.length, q.span, q.p.x, q.p.y, q.p.z, len(q.vel) * 3.6f, w.a || w.b ? same(w, me()) ? "you" : "somebody" : "nobody", q.stopIn, q.told ? " told" : "", q.frozen ? " frozen" : "", len(q.p - pos(me())));
        }
    }
    else if (c == "yieldme") { s >> g_yieldMe; }
    else if (c == "people") { s >> g_set.passengers; }
    else if (c == "fire4") { s >> g_fire[0] >> g_fire[1] >> g_fire[2] >> g_fire[3]; }
    else if (c == "pop") s >> g_pop;
    else if (c == "tunein") { s >> g_tuneIn[0] >> g_tuneIn[1] >> g_tuneIn[2] >> g_tuneIn[3] >> g_tuneBlast >> g_smokeName >> g_inName >> g_smokeUp; }
    else if (c == "tune") { s >> g_tune[0] >> g_tune[1] >> g_tune[2] >> g_tune[3]; }
    else if (c == "spins") { for (const Spin& q : g_spins) if (q.frames > 10) logf("spin: %llX %d frames, turned back %d times", (unsigned long long)q.v.b, q.frames, q.flips); g_spins.clear(); }
    else if (c == "old") { int o = 0; s >> o; g_old = o != 0; }
    else if (c == "weight") { s >> g_weight; for (Heavy& h : g_heavy) logf("weight: held %d times, now %.1f %.1f %.1f", h.held, h.was.x, h.was.y, h.was.z); }
    else if (c == "bare") {  // bare BITS: which of the bent models aren't drawn (their own memory: how many shapes each distance has)
        static std::vector<std::pair<uint16_t*, uint16_t>> was;
        int bits = 0, n = 0;
        s >> bits;
        for (auto& e : was) *e.first = e.second;
        was.clear();
        for (auto& w : wreck::g_all) if (w->state == 2) for (size_t i = 0; i < w->copies.size(); ++i) if (bits >> i & 1) for (int l = 0; l < 4; ++l) if (const uint64_t a = wreck::ptr(w->copies[i]->newModel + 0x50 + 8 * uint64_t(l))) {
            uint16_t* const k = reinterpret_cast<uint16_t*>(a + 8);
            was.push_back({k, *k}), *k = 0, ++n;
        }
        logf("bare: %d lists", n);
    }
    else if (c == "partly") {  // partly A B: parts A to B of the bent models aren't drawn
        static std::vector<std::pair<uint32_t*, uint32_t>> was;
        size_t p = 0, q = 0, i = 0;
        s >> p >> q;
        for (auto& e : was) *e.first = e.second;
        was.clear();
        for (auto& w : wreck::g_all) if (w->state == 2) for (auto& t : w->copies) for (auto& o : t->parts) { if (i >= p && i < q && o.list) {
            uint32_t* const k = reinterpret_cast<uint32_t*>(t->blocks[o.list].first + 8);
            was.push_back({k, *k}), *k = 0;
            if (q - p == 1) logf("partly %zu: model %llx lod %d paint %u, %u points, words %u, tris %d", i, t->model, o.lod, o.mat, o.n, o.triCount, o.tris != 0);
        } ++i; }
        logf("partly: %zu of %zu", was.size(), i);
    }
    else if (c == "hide") {  // hide A B: only for finding out which thing of the cabin is which; the rest is as it was
        static std::vector<std::pair<uint64_t, uint64_t>> hid;
        size_t p = 0, q = 0, i = 0;
        s >> p >> q;
        for (auto& h : hid) wreck::put(h.first + 8, h.second);
        hid.clear();
        for (auto& w : wreck::g_all) if (w->state == 2) for (auto& t : wreck::cabin(*w)) { if (i >= p && i < q) if (const uint64_t none = wreck::nothing(t.model)) hid.push_back({t.draw, wreck::ptr(t.draw + 8)}), wreck::put(t.draw + 8, none); ++i; }
        logf("hide: %zu of %zu", hid.size(), i);
    }
    else if (c == "pitonly") s >> wreck::g_pitOnly;
    else if (c == "shut") for (auto& w : wreck::g_all) wreck::closeRoof(&w->roof);  // tests: the hull's own collision again
    else if (c == "own") for (auto& w : wreck::g_all) for (auto& t : w->things) wreck::put(t.draw + 8, t.model);  // tests: the cabin's own things again
    else if (c == "pitfelt") {  // tests: the ground one stands on and the ground one sees, every half a metre round the newest hollow
        if (wreck::g_pits.empty()) return;
        const auto& p = *wreck::g_pits.back();
        const wreck::Hollow h = p.holes.back();
        wreck::Shape look;
        look.pit = true, look.holes = p.holes, look.sheet = p.sheet;
        FILE* f = nullptr;
        fopen_s(&f, (g_dir + "pitfelt.csv").c_str(), "w");
        const float R = 1.7f * h.r, e = std::max(std::fabs(h.from), std::fabs(h.to)) + R;
        for (float x = h.x - e; x <= h.x + e; x += 0.5f) for (float y = h.y - e; y <= h.y + e; y += 0.5f) {
            const float l = h.along(x, y);
            if (std::hypot(x - h.x - l * h.dx, y - h.y - l * h.dy) > R) continue;
            alignas(16) uint32_t hit[4] = {}, ent[4] = {};
            alignas(16) float at[4] = {}, nn[4] = {};
            const float z0 = h.level(x, y);
            const int k = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(x, y, z0 + 3), V(x, y, z0 - 4), 1, Entity{}, 7);
            if (!k || vh::invoke<uint32_t>(0xAEF704E212175383ull, k, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(at), reinterpret_cast<uint64_t>(nn), reinterpret_cast<uint64_t>(ent), FALSE) != 2) continue;
            if (f && (hit[0] & 0xFF)) fprintf(f, "%.2f,%.2f,%.3f,%.3f,%.3f\n", x - h.x, y - h.y, at[2] - z0, look.bend({x, y, z0}, 0).z - z0, wreck::hollows(p.holes, x, y, z0, false));
        }
        if (f) fclose(f);
        logf("pitfelt: r %.1f, %.1f to %.1f, %.2f deep, %zu pieces", h.r, h.from, h.to, h.deep, p.felt.size());
    }
    else if (c == "pit") { static int ids = 1000; float half = 0; wreck::Hollow h; s >> h.x >> h.y >> h.z >> h.r >> h.deep >> half; h.from = -half, h.to = half, h.id = ++ids, h.seed = rnd(1, 90); wreck::dig(h); }
    else if (c == "crater") s >> g_set.crater;
    else if (c == "fill") { for (auto& p : wreck::g_pits) { p->dead = true; if (p->state == 2) wreck::fill(p.get()); } }
    else if (c == "column") {  // column X Y Z DOWN FLAGS: everything a ray meets on its way down, one after the other
        float down = 20; int flags = 511;
        s >> x >> y >> z >> down >> flags;
        std::string t;
        const float z0 = z;
        for (int i = 0; i < 14 && z > z0 - down; ++i) {
            alignas(16) uint32_t hit[4] = {}, ent[4] = {};
            alignas(16) float end[4] = {}, nn[4] = {};
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(x, y, z), V(x, y, z0 - down), flags, me(), 7);
            if (!h || vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(nn), reinterpret_cast<uint64_t>(ent), FALSE) != 2 || !(hit[0] & 0xFF)) break;
            char b[60];
            snprintf(b, sizeof b, " %.2f(%.1f,%x)", end[2], nn[2], ent[0]);
            t += b, z = end[2] - 0.03f;
        }
        logf("column %.1f %.1f from %.1f:%s", x, y, z0, t.c_str());
    }
    else if (c == "lists") s >> wreck::g_lists;
    else if (c == "cut") s >> g_cut;
    else if (c == "parts") { int n = 0; for (uint64_t q : kScrap) n += hasModel(q); for (uint64_t q : kLuggage) n += hasModel(q); logf("parts loaded: %d of 14; made: %zu", n, g_crashes.empty() ? size_t(0) : g_crashes.back().things.size()); }
    else if (c == "gkeep") s >> wreck::g_keep;
    else if (c == "cabin") { for (auto& w : wreck::g_all) if (w->state == 1 || w->state == 2) for (auto& t : wreck::cabin(*w)) logf("reach %.2f cabin body %llX draw %llX model %llX at %.2f %.2f %.2f x %.2f %.2f %.2f y %.2f %.2f %.2f", wreck::reach(*w, t), t.body, t.draw, t.model, t.at.at.x, t.at.at.y, t.at.at.z, t.at.x.x, t.at.x.y, t.at.x.z, t.at.y.x, t.at.y.y, t.at.y.z); }
    else if (c == "walls") s >> wreck::g_walls;
    else if (c == "soot") { s >> g_smut >> g_smutSeen >> g_smutHurt >> g_smutHull; for (Craft& f : g_craft) scorch(f.v); }
    else if (c == "tell") s >> wreck::g_tell;
    else if (c == "onebone") s >> wreck::g_oneBone;
    else if (c == "oldrim") s >> wreck::g_oldRim;
    else if (c == "oldcage") s >> wreck::g_oldCage;
    else if (c == "groups") s >> wreck::g_groups;
    else if (c == "look") s >> wreck::g_look;
    else if (c == "finest") s >> wreck::g_finest;
    else if (c == "blast") s >> g_blast;
    else if (c == "calm") s >> wreck::g_calm;
    else if (c == "hold") { Entity e{}; int on = 1; s >> std::hex >> e.a >> e.b >> std::dec >> on; ENTITY::FREEZE_ENTITY_POSITION(e, on); logf("hold: %d", ENTITY::DOES_ENTITY_EXIST(e) & 0xFF); }  // hold A B 1
    else if (c == "bones" || c == "snap") {  // bones X Y Z R: the parts of the aircraft near it and where they hang; snap X Y Z R BONE: that one off
        s >> x >> y >> z >> k; int bone = -1; s >> bone;
        for (Craft& f : g_craft) {
            if (len(pos(f.v) - V(x, y, z)) > k) continue;
            const uint64_t o = objectOf(f.v);
            if (c == "snap") { const bool on = partOn(o, bone); const uint64_t got = on ? partOff(o, bone) : 0; logf("snap %d: was on %d, came off %llX, now on %d", bone, on, got, partOn(o, bone)); continue; }
            const Vector3 p0 = pos(f.v), fx1 = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(f.v, V(1, 0, 0)) - p0, fy1 = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(f.v, V(0, 1, 0)) - p0;
            for (int i = 0; i < 400; ++i) if (partOn(o, i)) {
                const Vector3 d = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(f.v, i) - p0;
                logf("bone %d: %.1f %.1f %.1f", i, d.x * fx1.x + d.y * fx1.y + d.z * fx1.z, d.x * fy1.x + d.y * fy1.y + d.z * fy1.z, d.z);
            }
        }
    }
    else if (c == "rays") {  // rays X Y R STEP: what lies there, by rays from above
        float step = 3; s >> x >> y >> k >> step;
        struct Seen { Entity e; int n; float top; Vector3 at; float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}; };
        std::vector<Seen> seen;
        for (float dx = -k; dx <= k; dx += step) for (float dy = -k; dy <= k; dy += step) {
            alignas(16) uint32_t hit[4] = {}; alignas(16) Entity ent{}; alignas(16) float end[4] = {}, no[4] = {};
            const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(V(x + dx, y + dy, 40), V(x + dx + 0.1f, y + dy + 0.1f, 0), 511, Entity{}, 7);
            if (!h || vh::invoke<uint32_t>(0xAEF704E212175383ull, h, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end), reinterpret_cast<uint64_t>(no), reinterpret_cast<uint64_t>(&ent), FALSE) != 2 || !(hit[0] & 0xFF)) continue;
            auto it = std::find_if(seen.begin(), seen.end(), [&](const Seen& q) { return same(q.e, ent); });
            if (it == seen.end()) { seen.push_back({ent, 0, -1e9f, V(0, 0, 0)}); it = seen.end() - 1; }
            ++it->n; if (end[2] > it->top) it->top = end[2], it->at = V(end[0], end[1], end[2]);
            for (int i = 0; i < 2; ++i) it->lo[i] = std::min(it->lo[i], end[i]), it->hi[i] = std::max(it->hi[i], end[i]);
        }
        for (const Seen& q : seen) {
            const uint64_t o = objectOf(q.e); const Vector3 p = pos(q.e);
            const bool there = ENTITY::DOES_ENTITY_EXIST(q.e) & 0xFF;
            logf("ray %llX %llX: x %.0f..%.0f y %.0f..%.0f, %d hits, top %.1f at %.1f %.1f; there %d type %u obj %llX cls %llX pos %.1f %.1f %.1f", (unsigned long long)q.e.a, (unsigned long long)q.e.b, q.lo[0], q.hi[0], q.lo[1], q.hi[1], q.n, q.top, q.at.x, q.at.y, there, there ? unsigned(ENTITY::GET_ENTITY_TYPE(q.e)) : 99u, o, o ? wreck::ptr(o) - wreck::base() : 0, p.x, p.y, p.z);
        }
    }
    else if (c == "watch") s >> k, g_quiet = k <= 0;  // watch 0: nothing blows up
    else if (c == "near") {  // near X Y Z R: objects there: where in memory, their model's box, whether they hang on an aircraft
        s >> x >> y >> z >> k;
        static std::vector<Entity> all(8192);
        const int n = std::min(8192, worldGetAll(VH_WORLD_OBJECTS, all.data(), 8192));
        logf("near: %d objects in the world", n);
        for (int i = 0; i < n; ++i) {
            const Vector3 p = pos(all[size_t(i)]);
            if (len(p - V(x, y, z)) > k) continue;
            const uint64_t o = objectOf(all[size_t(i)]), d = wreck::ptr(o + 0x28), m = wreck::ptr(d + 8);
            float b[8] = {};
            wreck::peek(m + 0x30, b, sizeof b);
            logf("  obj %llX draw %llX cls %llX model %llX cls %llX box %.1f %.1f %.1f / %.1f %.1f %.1f at %.1f %.1f %.1f on %d", o, d, wreck::ptr(d) - wreck::base(), m, wreck::ptr(m) - wreck::base(), b[0], b[1], b[2], b[4], b[5], b[6], p.x, p.y, p.z, ENTITY::IS_ENTITY_ATTACHED(all[size_t(i)]) & 0xFF);
        }
    }
    else if (c == "views") {  // how the device makes a list of views
        void* dev = wreck::device();
        static const uint8_t kHeap[16] = {0x1d, 0x47, 0xfb, 0x8e, 0x6c, 0x61, 0x49, 0x4f, 0x90, 0xf7, 0x12, 0x7b, 0xb7, 0x63, 0xfa, 0x51};
        const uint32_t desc[4] = {0, 64, 0, 0};
        void* h = nullptr;
        const long hr = (*reinterpret_cast<long(__stdcall***)(void*, const void*, const void*, void**)>(dev))[14](dev, desc, kHeap, &h);
        logf("views: %lX list %p dev %p", hr, h, dev);
        for (int i = 0; i < 24; ++i) logf("  dev[%d] %llX%s", i + 7, (*reinterpret_cast<uint64_t**>(dev))[i + 7], "");
        if (h) {
            for (int i = 7; i < 14; ++i) logf("  list[%d] %llX", i, (*reinterpret_cast<uint64_t**>(h))[i]);
            for (int i = 8; i < 12; ++i) logf("  words %d %llX", i, reinterpret_cast<uint64_t*>(h)[i]);
            uint64_t at[2] = {};
            uint64_t r = 0;
            r = reinterpret_cast<uint64_t>((*reinterpret_cast<void*(__stdcall***)(void*, uint64_t*)>(h))[9](h, at));
            logf("  first %llX returned %llX (at %p)", at[0], r, (void*)at);
            logf("  step %u", (*reinterpret_cast<uint32_t(__stdcall***)(void*, int)>(dev))[15](dev, 0));
        }
    }
    else if (c == "card") {  // card BYTES: memory for the graphics card, for trying things out
        size_t n = 0; s >> n;
        Card m; const long r = cardMemory(n, &m);
        logf("card %lX at %p gpu %llX what %p", r, m.at, m.gpu, m.what);
    }
    else if (c == "ent") {  // ent X Y Z R: where the game has the aircraft near it
        s >> x >> y >> z >> k;
        for (Craft& f : g_craft) if (len(pos(f.v) - V(x, y, z)) < k) logf("ent %llX base %llX len %.0f", objectOf(f.v), reinterpret_cast<uint64_t>(getGameBase()), f.length);
    }
    else if (c == "jitter") g_jitter = 60;
    else if (c == "away") {  // away MODELKEY X Y Z R HOW: the first of that kind there taken away, in one of several ways; is it gone?
        unsigned long long key = 0;
        int how = 0;
        s >> std::hex >> key >> std::dec >> x >> y >> z >> k >> how;
        for (Craft& f : g_craft) if (ENTITY::DOES_ENTITY_EXIST(f.v) && len(pos(f.v) - V(x, y, z)) < k && modelOf(f.v) == key) {
            alignas(16) uint64_t room[4] = {};
            Entity& v = *reinterpret_cast<Entity*>(room + (how & 16 ? 0 : 1));  // on 16 bytes, or just beside
            v = f.v;
            const Entity had = v;
            const int own = 0;
            if (how & 1) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
            if (how & 2) VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&v));
            if (how & 4) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
            if (how & 8) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&v));
            if (how & 32) vh::invoke<void>(0x18DF83E9A16B15F6ull, had);
            if (how & 64) ENTITY::SET_ENTITY_COORDS(had, V(x, y, -150), FALSE, FALSE, FALSE, FALSE, -1.f);
            const bool now0 = ENTITY::DOES_ENTITY_EXIST(had);
            for (int i = 1; i <= 8; ++i) { WAIT(500); if (!(ENTITY::DOES_ENTITY_EXIST(had) & 0xFF)) { logf("away %d: gone after %.1f s", how, i * 0.5f); return; } }
            logf("away %d: it was %d; %d right after, %d four seconds later; handle %llX %llX -> %llX %llX", how, own, int(now0), int(ENTITY::DOES_ENTITY_EXIST(had) != 0), had.a, had.b, v.a, v.b);
            return;
        }
        logf("away: none there");
    }
    else if (c == "someone") {  // someone MODELKEY X Y Z: a person made, and taken away again: gone?
        unsigned long long key = 0;
        s >> std::hex >> key >> std::dec >> x >> y >> z;
        Ped p{};
        if (!makePed(key, V(x, y, z), 0.f, &p)) { logf("someone: not made"); return; }
        WAIT(1000);
        Entity e = p;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
        WAIT(700);
        logf("someone: made; %s", ENTITY::DOES_ENTITY_EXIST(p) & 0xFF ? "STILL THERE" : "gone");
    }
    else if (c == "numbers") {  // the game's numbers for things: how many are in use; numbers KIND: before and after all of a kind are listed (0 none)
        int kind = -1;
        s >> kind;
        const auto say = [&](const char* w) { const uint64_t p = wreck::ptr(wreck::base() + 0x98F84A0); logf("numbers %s: size %u, +C %u, used %u, +14 %u, next %X, %X %X", w, wreck::at<uint32_t>(p + 8), wreck::at<uint32_t>(p + 0xC), wreck::at<uint32_t>(p + 0x10), wreck::at<uint32_t>(p + 0x14), wreck::at<uint32_t>(p + 0x20), wreck::at<uint32_t>(p + 0x30), wreck::at<uint32_t>(p + 0x34)); };
        say("now");
        if (kind >= 0) { std::vector<Entity> v(8192); const int n = worldGetAll(kind, v.data(), kind == VH_WORLD_OBJECTS ? 200 : 2048); logf("listed %d", n); say("after"); }
    }
    else if (c == "flip") g_flip = true;  // tests: the next engine on its way rolls over
    else if (c == "eye") {  // eye X Y Z TX TY TZ FOV: a camera there, looking at that; eye off  (for VISE, where there's no console)
        static int cam = 0;
        float a = 0, b = 0, d = 0, f = 60;
        if (!(s >> x >> y >> z >> a >> b >> d)) { CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0); return; }
        s >> f;
        for (uint64_t k : {0x0CEA8DC61AEF4284ull, 0x019286A9ull, 0x1AEF4284ull}) if (cam <= 0) cam = vh::invoke<int>(0x15B993B9A8320786ull, k, FALSE), logf("look: key %llX gives camera %d", k, cam);  // DEFAULT_SCRIPTED_CAMERA
        CAM::SET_CAM_COORD(cam, V(x, y, z), FALSE), CAM::SET_CAM_ROT(cam, V(std::atan2(d - z, std::hypot(a - x, b - y)), 0, std::atan2(x - a, b - y)), 2, FALSE);
        CAM::SET_CAM_FOV(cam, f), CAM::SET_CAM_ACTIVE(cam, TRUE), CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    }
    else if (c == "me") s >> x >> y >> z, TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), TRUE, TRUE), ENTITY::SET_ENTITY_COORDS(me(), V(x, y, z), FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_INVINCIBLE(me(), TRUE), CLOCK::SET_CLOCK_TIME(12, 0, 0, TRUE), CLOCK::PAUSE_CLOCK(TRUE, TRUE), PLAYER::SET_MAX_WANTED_LEVEL(0), vh::invoke<void>(0x6D738559B1B46693ull, 0), vh::invoke<void>(0x3CDC5451252F7504ull, 0, TRUE), vh::invoke<void>(0x76DA47ADCB9CF589ull, 0, TRUE);
    else if (c == "stand") {  // stand MODELKEY X Y Z HEADING: an aircraft standing there
        unsigned long long key = 0;
        float a = 0;
        s >> std::hex >> key >> std::dec >> x >> y >> z >> a;
        Vehicle v{};
        if (!makeVehicle(key, pos(me()) + V(0, 4, 0), 0.f, &v)) { logf("no such aircraft"); return; }
        ENTITY::SET_ENTITY_COORDS(v, V(x, y, z), FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_HEADING(v, a);
        WAIT(300), ENTITY::SET_ENTITY_VELOCITY(v, V(0, 0, -2));  // else it hangs where it was put
        logf("stands: %016llX", key);
    }
    else if (c == "scan") { int n = 1; s >> n; std::thread([n] { for (int i = 0; i < n; ++i) wreck::lookForBlocks(now()), Sleep(300); }).detach(); }  // tests: look for the ground N times
    else if (c == "wet") {  // wet X Y: what the game says about water there
        s >> x >> y;
        for (float h : {-2.f, 1.f, 3.f, 6.f, 12.f, 30.f}) {
            alignas(16) float w[4] = {-99}, u[4] = {-99}, q[4] = {-99};
            const int a = WATER::GET_WATER_HEIGHT(V(x, y, h), reinterpret_cast<Any>(w)), b = WATER::GET_WATER_HEIGHT_NO_WAVES(V(x, y, h), reinterpret_cast<Any>(u)), d = int(WATER::TEST_VERTICAL_PROBE_AGAINST_ALL_WATER(V(x, y, h), 1, reinterpret_cast<Any>(q)));
            logf("wet from %.0f: %d %.2f, no waves %d %.2f, probe %d %.2f %.2f %.2f; ground %.2f", h, a & 0xFF, w[0], b & 0xFF, u[0], d, q[0], q[1], q[2], ground(V(x, y, h)));
        }
    }
    else if (c == "part") {  // part X Y Z R HEX...: puts parts on every aircraft near it
        s >> x >> y >> z >> k;
        std::vector<uint32_t> ids;
        for (std::string w; s >> w;) ids.push_back(uint32_t(strtoul(w.c_str(), nullptr, 16)));
        for (Craft& f : g_craft) if (len(pos(f.v) - V(x, y, z)) < k) for (uint32_t id : ids) logf("part %08X: %d", id, addVehiclePart(f.v, id));
    }
    else if (c == "wipe") {  // wipe R: no aircraft within R m of the camera's target X Y Z
        s >> x >> y >> z >> k;
        for (Craft& f : g_craft) if (ENTITY::DOES_ENTITY_EXIST(f.v) && len(pos(f.v) - V(x, y, z)) < k) { Vehicle v = f.v; ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE); VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&v)); }
        GRAPHICS::REMOVE_PARTICLE_FX_IN_RANGE(V(x, y, z), k);
    } else if (c == "black") {  // every aircraft near X Y Z painted black, each paint slot; what it had is in the log
        s >> x >> y >> z >> k;
        for (Craft& f : g_craft) if (len(pos(f.v) - V(x, y, z)) < k) {
            uint32_t had[64] = {};
            const int n = getVehicleParts(f.v, had, 64);
            std::string t;
            char b[16];
            for (int i = 0; i < n && i < 64; ++i) snprintf(b, sizeof b, " %08X", had[i]), t += b;
            for (int i = 1; i <= 5; ++i) { uint32_t p = 0, col = 0; float d = 0; const BOOL ok = vehiclePaintNearest(f.v, i, 0x040404, &p, &col, &d); logf("slot %d: %d part %08X colour %06X", i, ok, p, col); }
            logf("had %d:%s", n, t.c_str());
        }
    }
    else if (c == "fly") {  // fly MODELKEY X Y Z VX VY VZ: a new aircraft in the air, nose the way it goes, left to fly on
        unsigned long long key = 0;
        float a, b, d;
        s >> std::hex >> key >> std::dec >> x >> y >> z >> a >> b >> d;
        Vehicle v{};
        if (!makeVehicle(key, pos(me()) + V(0, 4, 0), 0.f, &v)) { logf("no such aircraft"); return; }
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v, TRUE);
        WAIT(100);
        ENTITY::SET_ENTITY_COORDS(v, V(x, y, z), FALSE, FALSE, FALSE, FALSE, -1.f);
        ENTITY::SET_ENTITY_ROTATION(v, V(std::atan2(d, std::hypot(a, b)), 0, std::atan2(-a, b)), 2, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(me(), FALSE);
        PED::SET_PED_INTO_VEHICLE(me(), v, -1);  // you fly it: one with nobody in it hangs where it is
        g_flown = v;
        Vector3 was = pos(v);
        int moved = 0;
        for (int i = 0; i < 240 && moved < 3; ++i) {
            if (i % 10 == 5) PHYSICS::ACTIVATE_PHYSICS(v), ENTITY::SET_ENTITY_VELOCITY(v, V(a, b, d));
            WAIT(0);
            const Vector3 q = pos(v);
            moved = len(q - was) > 0.6f ? moved + 1 : 0, was = q;
        }
        const Vector3 p = pos(v);
        logf("flies %d: %.1f %.1f %.1f", moved, p.x, p.y, p.z);
    } else logf("what? %s", l.c_str());
}
void labTick() {
    const std::string f = g_dir + "PlaneCrash.run";
    if (GetFileAttributesA(f.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::vector<std::string> L;
    { std::ifstream i(f); for (std::string l; std::getline(i, l);) if (!l.empty()) L.push_back(l); }
    DeleteFileA(f.c_str());
    for (auto& l : L) labLine(l);
}
#endif

// Switched off in the menu: what has crashed goes on to its end, and the game's aircraft are the game's again. Switched on: where they were before says nothing about how fast they are.
bool g_wasOn = true;
void onOff() {
    if (g_wasOn == g_set.on) return;
    g_wasOn = g_set.on;
    for (Craft& c : g_craft) if (c.alive && !c.burning && !c.smoulder && ENTITY::DOES_ENTITY_EXIST(c.v)) {
        c.at = 0, c.played = g_played, c.vel = {}, c.past.clear(), c.said = 0, c.had2 = ENTITY::GET_ENTITY_HEALTH(c.v);
        if (g_set.on && c.had2 <= 0) c.alive = false;  // lost while it was off: that was the game's
        if (c.frozen) c.frozen = false, ENTITY::FREEZE_ENTITY_POSITION(c.v, FALSE);
        if (!g_set.on && c.set) c.set = false, VEHICLE::SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE(c.v, TRUE);
    }
    logf("switched %s", g_set.on ? "on" : "off");
}
void script() {
    loadSettings();
    g_wasOn = g_set.on;
    menu::begin();
    logf("Enhanced Airliners is here");
    fx::g_full = makeRoom;
    wreck::g_again = [](const Entity& v) { g_unscorched.push_back({v, now() + 20, 2}); };
    for (;;) {
#ifdef LAB
        static double ms[3], next = 0; static int frames = 0;
        LARGE_INTEGER f, a, b, c2, d; QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a);
        popFlown();
        playOn(), follow();
        onOff();
        if (g_set.on) watch();
        QueryPerformanceCounter(&b);
        if (g_set.on || !g_crashes.empty()) go();
        QueryPerformanceCounter(&c2);
        wreck::tick();
        QueryPerformanceCounter(&d);
        const double k = 1000.0 / double(f.QuadPart);
        {  // a frame that took long: how much of it was ours, and where
            static LARGE_INTEGER was{};
            const double all = was.QuadPart ? double(a.QuadPart - was.QuadPart) * k : 0, w1 = double(b.QuadPart - a.QuadPart) * k, w2 = double(c2.QuadPart - b.QuadPart) * k, w3 = double(d.QuadPart - c2.QuadPart) * k;
            static double before[3];
            if (g_frames && (all > 70 || w1 + w2 + w3 > 8)) logf("frame: %.0f ms; the last one's watch %.1f, go %.1f, wreck %.1f; now %.1f, %.1f, %.1f", all, before[0], before[1], before[2], w1, w2, w3);
            before[0] = w1, before[1] = w2, before[2] = w3, was = a;
        }
        ms[0] += double(b.QuadPart - a.QuadPart) * k, ms[1] += double(c2.QuadPart - b.QuadPart) * k, ms[2] += double(d.QuadPart - c2.QuadPart) * k, ++frames;
        if (now() >= next) {
            if (!g_crashes.empty()) logf("cost: %d frames; ms a frame: watch %.2f, go %.2f, wreck %.2f; loops %zu, things %zu", frames, ms[0] / frames, ms[1] / frames, ms[2] / frames, g_crashes.back().loops.size(), g_crashes.back().things.size());
            ms[0] = ms[1] = ms[2] = 0, frames = 0, next = now() + 1;
        }
#else
        playOn();
        onOff();
        if (g_set.on) watch();
        if (g_set.on || !g_crashes.empty()) go();
        wreck::tick();
#endif
#ifdef LAB
        labTick();
#endif
        sootOn();
        WAIT(0);
    }
}
#ifdef LAB  // what a stop looks like from inside: written beside the log at once
void note(const char* what, unsigned long code, void* at, void* data) {
    static volatile long said = 0;
    if (InterlockedIncrement(&said) > 400) return;
    char b[4000];
    HMODULE m = nullptr;
    char name[MAX_PATH] = "?";
    const auto where = [&](void* a) { m = nullptr; GetModuleHandleExA(6, static_cast<const char*>(a), &m); name[0] = 0; if (m) GetModuleFileNameA(m, name, MAX_PATH); const char* s = strrchr(name, 92); return s ? s + 1 : name; };
    const char* w = where(at);
    int n = snprintf(b, sizeof b, "%lu %s %08lX at %s+%llX data %p thread %lu, last native %llX:", GetTickCount(), what, code, w, (unsigned long long)at - (unsigned long long)m, data, GetCurrentThreadId(), (unsigned long long)vh::lastNative);
    void* st[60];
    const int k = CaptureStackBackTrace(1, code == 0xC0000005 ? 16 : 60, st, nullptr);
    for (int i = 0; i < k && n < 3800; ++i) { w = where(st[i]); n += snprintf(b + n, sizeof b - n, " %.18s+%llX", w, (unsigned long long)st[i] - (unsigned long long)m); }
    b[n++] = 10;
    HANDLE f = CreateFileA((g_dir + MOD_FILE "-stop.txt").c_str(), FILE_APPEND_DATA, 7, nullptr, OPEN_ALWAYS, 0, nullptr);
    DWORD x;
    if (f != INVALID_HANDLE_VALUE) WriteFile(f, b, DWORD(n), &x, nullptr), CloseHandle(f);
}
LONG CALLBACK onFault(EXCEPTION_POINTERS* e) {
    const auto& r = *e->ExceptionRecord;
    if (r.ExceptionCode == 0xC0000005 || r.ExceptionCode == 0x80000003 || r.ExceptionCode == 0xC0000374 || r.ExceptionCode == 0xC00000FD || r.ExceptionCode == 0xC000001D || r.ExceptionCode == 0xE06D7363) note("fault", r.ExceptionCode, r.ExceptionAddress, r.NumberParameters > 1 ? (void*)r.ExceptionInformation[1] : nullptr);
    return EXCEPTION_CONTINUE_SEARCH;
}
void* g_onFault = nullptr;
#endif
BOOL APIENTRY DllMain(HMODULE m, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        g_module = m;
        char p[MAX_PATH];
        GetModuleFileNameA(m, p, MAX_PATH);
        g_dir = p;
        g_dir.resize(g_dir.find_last_of("\\/") + 1);
#ifdef LAB
        g_onFault = AddVectoredExceptionHandler(1, onFault);
        std::set_terminate([] { note("terminate", 0, nullptr, nullptr); TerminateProcess(GetCurrentProcess(), 77); });
#endif
        scriptRegister(m, script);
        scriptRegisterAdditionalThread(m, brigade), scriptRegisterAdditionalThread(m, brigadeNear);
        scriptRegisterAdditionalThread(m, passengers), scriptRegisterAdditionalThread(m, thrower), scriptRegisterAdditionalThread(m, menu::run);
    } else if (why == DLL_PROCESS_DETACH) {
#ifdef LAB
        RemoveVectoredExceptionHandler(g_onFault);
#endif
        scriptUnregister(m);
    }
    return TRUE;
}
