// The settings on the screen: a page that any menu made for mod_menu.h shows (Enhanced Gore's does), and a menu of our own for when there's no such one.
// The page's functions only keep a value; menu() below, a script thread of its own, does the rest: it goes on drawing while a crash waits for something.
#pragma once
#include "mod_menu.h"
#include <unordered_map>
#include <utility>

namespace menu {
constexpr char kVersion[] = "1.0";
bool g_ready = false, g_started = false, g_gone = false;  // gone: unloaded, but still in memory
double g_changed = 0;

// ---- the page ----
enum When { kNow, kNext, kSoon };  // kNext: a crash that's going on keeps what it began with; kSoon: once it's been left alone for a second
struct Row {
    const char* ini;
    int kind;
    const char *en, *zh, *aboutEn, *aboutZh, *unitEn, *unitZh;
    int standard, least, most, step, decimals;
    When when;
    int (*get)();
    void (*put)(int);
    int v = 0, used = 0;  // as chosen, as it is in use
    bool save = false;
};
#define ON_OFF(NAME, EN, ZH, ABOUT, ABOUT_ZH, STD, WHEN, VAR) {NAME, MODMENU_TOGGLE, EN, ZH, ABOUT, ABOUT_ZH, "", "", STD, 0, 1, 1, 0, WHEN, [] { return int(VAR); }, [](int v) { VAR = v != 0; }}
#define HEAD(EN, ZH) {nullptr, MODMENU_HEADING, EN, ZH, "", "", "", "", 0, 0, 0, 1, 0, kNow, nullptr, nullptr}
#define NEXT_EN " Counts from the next crash on."
#define NEXT_ZH "\u4e0b\u4e00\u6b21\u589c\u6a5f\u8d77\u751f\u6548\u3002"
Row g_rows[] = {
    ON_OFF("Enabled", "Realistic Crashes", "真實墜機", "Aircraft burn, break open and leave a wreck, as in a real crash. Off: only the game's own explosion.", "飛機會像真的一樣起火、燒穿、留下殘骸。關掉就只剩遊戲原本的爆炸。", 1, kNow, g_set.on),
    HEAD("The Crash", "墜毀"),
    {"ImpactKmh", MODMENU_INT, "Blows Up Above", "撞擊爆炸速度", "It blows up when it comes down on the ground faster than this. Into a wall: twice as much lost at once.", "下墜撞地超過這個時速就爆炸。撞牆是兩倍。", "km/h", "km/h", 45, 15, 300, 5, 0, kNow,
     [] { return int(std::lround(g_set.impactKmh)); }, [](int v) { g_set.impactKmh = float(v); }},
    ON_OFF("Joints", "Only What's Hit Comes Off", "打哪裡掉哪裡", "A rocket takes off only the part it hits. Only one into the middle of the hull sets the whole aircraft on fire.", "火箭打到哪裡，就從關節掉哪裡。打中間機身，整架才會燒起來。", 1, kNow, g_set.joints),
    ON_OFF("Dents", "Openings in the Roof", "機頂燒穿開洞", "The fire burns openings in the roof, and one can look and jump into the cabin." NEXT_EN, "火會把機頂燒出洞，看得到客艙，也能跳進去。" NEXT_ZH, 1, kNext, g_set.dented),
    {"Bent", MODMENU_TOGGLE, "Dented Hull and Wings", "機身機翼凹折", "The hull and the wings are bent and dented as well." NEXT_EN, "機身和機翼也會凹折。" NEXT_ZH, "", "", 0, 0, 1, 1, 0, kNext, [] { return int(!wreck::g_flat); }, [](int v) { wreck::g_flat = v == 0; }},
    ON_OFF("BreakApart", "Breaks in Pieces", "斷成幾截", "The hull breaks apart. The cabin inside is gone then." NEXT_EN, "機身會斷開，但客艙內裝會消失。" NEXT_ZH, 0, kNext, g_set.broken),
    ON_OFF("Crater", "The Ground Gives Way", "地面凹陷", "Where an aircraft comes down on the airport's flat ground, it leaves a hollow one can walk into." NEXT_EN, "飛機摔在機場平地上，會壓出能走進去的凹痕。" NEXT_ZH, 1, kNext, g_set.crater),
    ON_OFF("Damage", "The Blast Hurts Others", "爆炸波及周圍", "People and vehicles near by are hurt.", "附近的人和車會受傷害。", 1, kNow, g_set.damage),
    ON_OFF("Shake", "Camera Shakes", "鏡頭震動", "The camera shakes when it blows up.", "爆炸時鏡頭會震動。", 1, kNow, g_set.shake),
    HEAD("Fire", "火焰"),
    {"Size", MODMENU_INT, "Fire and Smoke", "火焰與濃煙大小", "How large the fires and the smoke are. Larger ones cost more frames.", "火和煙的大小。越大越吃效能。", "", "", 100, 50, 200, 10, 2, kNow,
     [] { return int(std::lround(g_set.size * 100)); }, [](int v) { g_set.size = v / 100.f; }},
    {"Blast", MODMENU_INT, "Fireballs", "爆炸火球大小", "How large the fireballs of the explosion are.", "爆炸那一下的火球大小。", "", "", 25, 5, 150, 5, 2, kNow, [] { return int(std::lround(g_blast * 100)); }, [](int v) { g_blast = v / 100.f; }},
    {"BurnMinutes", MODMENU_INT, "Burns For", "殘骸燃燒時間", "How long a wreck burns when nobody puts it out.", "沒人滅火時，殘骸會燒多久。", "min", "分鐘", 50, 2, 300, 10, 1, kNow, [] { return int(std::lround(g_set.burnMinutes * 10)); }, [](int v) { g_set.burnMinutes = v / 10.f; }},
    {"BlowAfter", MODMENU_INT, "Blows Up After", "燒多久後爆炸", "Only where the fire brigade can't come: an airliner on the ground blows up this long after both openings burn.", "只在消防車到不了的地方：地面客機兩個洞都起火後，過這麼久爆炸。", "s", "秒", 20, 1, 300, 5, 0, kNow,
     [] { return int(std::lround(g_set.delay)); }, [](int v) { g_set.delay = float(v); }},
    HEAD("Airport", "機場"),
    ON_OFF("Brigade", "Fire Brigade", "消防隊", "At the airport five fire engines and two ambulances come, put the fire out in about two minutes and drive back.", "在機場會有 5 台消防車和 2 台救護車開過來，約兩分鐘滅火後開回去。", 1, kNow, g_set.brigade),
    {"Passengers", MODMENU_INT, "Passengers in a 747", "747 乘客人數", "People in the cabin of a 747 near you. They're away while you fly it. Many cost frames.", "你附近的 747 客艙坐幾個人。你開它時會先消失。人越多越吃效能。", "", "人", 40, 0, 100, 5, 0, kSoon,
     [] { return g_set.passengers; }, [](int v) { g_set.passengers = v, g_reseat = true; }},
    {nullptr, MODMENU_ACTION, "Reset These Settings", "還原這些設定", "Every setting of Enhanced Airliners as it was at first.", "把增強客機的所有設定改回預設值。", "", "", 0, 0, 1, 1, 0, kNow, nullptr, nullptr}};
#undef ON_OFF
#undef HEAD
constexpr int kRows = int(sizeof g_rows / sizeof *g_rows);

bool chinese(const char* l) { return l && (!_stricmp(l, "zh-TW") || !_stricmp(l, "zh-HK") || !_stricmp(l, "zh-MO") || !_strnicmp(l, "zh-Hant", 7)); }
int32_t count() { return kRows; }
int valueOf(const char* ini) { for (const Row& r : g_rows) if (r.ini && !strcmp(r.ini, ini)) return r.v; return 0; }
int32_t row(int32_t i, const char* language, ModMenuRow* o) {
    if (i < 0 || i >= kRows || !o) return 0;
    const Row& r = g_rows[i];
    const bool zh = chinese(language);
    const uint32_t size = o->size >= sizeof(ModMenuRow) ? o->size : uint32_t(sizeof(ModMenuRow));
    *o = {size, r.kind, zh ? r.zh : r.en, zh ? r.aboutZh : r.aboutEn, "", zh ? r.unitZh : r.unitEn, r.v, r.standard, r.least, r.most, r.step, r.decimals, 0};
    if (r.ini && i) o->idle = !valueOf("Enabled") || (!strcmp(r.ini, "Bent") && !valueOf("Dents") && !valueOf("BreakApart"));
    return 1;
}
void set(int32_t i, int32_t v) {
    if (i < 0 || i >= kRows) return;
    Row& r = g_rows[i];
    if (r.kind == MODMENU_ACTION) { for (Row& q : g_rows) if (q.ini && q.v != q.standard) q.v = q.standard, q.save = true; }
    else if (r.ini && (v = std::min(r.most, std::max(r.least, v))) != r.v) r.v = v, r.save = true;
    g_changed = now();
}
const ModMenuPage g_page{sizeof(ModMenuPage), "planecrash", "Enhanced Airliners", kVersion, count, row, set, 0x2B5CE6FF};

std::string file() { return g_dir + MOD_FILE ".ini"; }
std::string stored(const char* k, const char* d) { char b[60]; GetPrivateProfileStringA(MOD_FILE, k, d, b, sizeof b, file().c_str()); return b; }
void store(const char* k, const std::string& v) { WritePrivateProfileStringA(MOD_FILE, k, v.c_str(), file().c_str()); }  // the rest of the file stays as it is
std::string written(int v, int decimals) {
    char b[40];
    snprintf(b, sizeof b, "%.*f", decimals, double(v) / std::pow(10., decimals));
    return b;
}
void apply() {  // what has been chosen comes into use, and into the file
    if (!g_changed) return;
    const double t = now();
    bool busy = false, waits = false;  // busy: a crash is still on its way to its openings
    for (const Crash& c : g_crashes) busy |= c.roofAt == 0 && !c.putOut && t - c.t0 < (c.low ? 90 : 45);
    for (Row& r : g_rows) if (r.put && r.used != r.v) {
        if ((r.when == kNext && busy) || (r.when == kSoon && t - g_changed < 1)) { waits = true; continue; }
        r.used = r.v, r.put(r.v);
    }
    if (t - g_changed < 1) return;
    for (Row& r : g_rows) if (r.save) r.save = false, store(r.ini, written(r.v, r.decimals)), logf("menu: %s=%s", r.ini, written(r.v, r.decimals).c_str());
    if (!waits) g_changed = 0;
}

// ---- what newer ViceHooks have, looked up so that older ones and VISE do without ----
template <class F> F found(const char* name) {
    static const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
struct Api {
    float (*width)(const char*, float);
    float (*widthIn)(const char*, float, int);
    void (*textIn)(const char*, float, float, float, uint32_t, int, int);
    void (*poly)(const float*, int, uint32_t);
    void (*gradient)(float, float, float, float, uint32_t, uint32_t, int, float, float);
    int (*push)(HMODULE, const char*, uint32_t);
    BOOL (*pop)(int);
    BOOL (*isTop)(int);
    int (*top)(char*, int);
    BOOL (*holdPad)(HMODULE, const char*, uint32_t);
    int (*claim)(HMODULE, const char*, const int*, int, const char*);
    void (*release)(int);
    int (*hookKey)(int);
} g_vh{};

// ---- drawing: sizes are pixels of a window 1080 high, on whole pixels of the real one ----
constexpr float kTall = 1080;
constexpr int kPlain = 0, kTitle = 2;  // ViceHook's fonts: Segoe UI SemiBold, Bahnschrift Bold Condensed
constexpr uint32_t kText = 0xF2EEECFF, kHair = 0xFFFFFF1C, kTrack = 0xFFFFFF2A;
// Each mod's part has its colour, and the whole menu turns to that of the part one is in: ours royal blue, others the red of Enhanced Gore.
struct Look { uint32_t ground, foot, main, dark, soft, faint, pale, headTop, headLow, rowFrom, rowTo, edge, off; };
constexpr Look kRedLook = {0x130B0DF2, 0x0C0708F8, 0xC82832FF, 0x7A141CFF, 0xB9ACAAFF, 0x857674FF, 0xE08C88FF, 0x5E1017FF, 0x26090CFF, 0xA31B25E0, 0x4A0F15A0, 0xFF5A62FF, 0x4A3C3EFF};
constexpr Look kBlueLook = {0x0A0D17F2, 0x06080FF8, 0x2B5CE6FF, 0x18358AFF, 0xAAB0BDFF, 0x737B8CFF, 0x8FAEF8FF, 0x12308CFF, 0x0A1640FF, 0x1D49C2E0, 0x0F2768A0, 0x6F9BFFFF, 0x3A4050FF};
Look g_l = kBlueLook;
uint32_t mixed(uint32_t a, uint32_t b, float t) {
    uint32_t c = 0;
    for (int i = 0; i < 32; i += 8) c |= uint32_t(std::lround(float(a >> i & 255) * (1 - t) + float(b >> i & 255) * t)) << i;
    return c;
}
Look lookOf(const ModMenuPage* p) {  // of a mod's part; this menu's own rows are ours
    if (!p || p == &g_page) return kBlueLook;
    const uint32_t c = p->accent | 0xFF;
    if (!p->accent || c == kRedLook.main) return kRedLook;  // Enhanced Gore's own shades, not made ones
    if (c == kBlueLook.main) return kBlueLook;
    const auto to = [&](uint32_t end, float t, uint32_t alpha) { return (mixed(c, end, t) & 0xFFFFFF00u) | alpha; };
    return {to(0x0A0A0CFF, 0.93f, 0xF2), to(0x060608FF, 0.96f, 0xF8), c, to(0x000000FF, 0.4f, 0xFF), to(0xB4B4B8FF, 0.88f, 0xFF), to(0x7C7C80FF, 0.88f, 0xFF), to(0xFFFFFFFF, 0.5f, 0xFF),
            to(0x000000FF, 0.45f, 0xFF), to(0x000000FF, 0.75f, 0xFF), to(0x000000FF, 0.2f, 0xE0), to(0x000000FF, 0.6f, 0xA0), to(0xFFFFFFFF, 0.3f, 0xFF), to(0x44444AFF, 0.85f, 0xFF)};
}
void turn(const Look& want, float dt) {  // over to it in 0.22 s
    static Look from = kBlueLook, goal = kBlueLook;
    static float t = 1;
    if (memcmp(&goal, &want, sizeof want)) from = g_l, goal = want, t = 0;
    t = std::min(1.f, t + dt / 0.22f);
    const float k = t * t * (3 - 2 * t);
    const uint32_t *a = &from.ground, *b = &goal.ground;
    for (size_t i = 0; i < sizeof(Look) / 4; ++i) (&g_l.ground)[i] = mixed(a[i], b[i], k);
}
float g_w = 1920, g_h = 1080, g_alpha = 1;
float px(float u) { return std::floor(u * g_h / kTall + 0.5f); }
uint32_t seen(uint32_t c) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFF) * g_alpha); }
void box(float x, float y, float w, float h, uint32_t c) {
    const float l = px(x), t = px(y), r = std::max(l + 1, px(x + w)), b = std::max(t + 1, px(y + h));
    drawRect(l / g_w, t / g_h, (r - l) / g_w, (b - t) / g_h, seen(c));
}
void fade(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float round = 0) {
    if (!g_vh.gradient) return box(x, y, w, h, across ? from : to);
    const float l = px(x), t = px(y), r = std::max(l + 1, px(x + w)), b = std::max(t + 1, px(y + h));
    g_vh.gradient(l / g_w, t / g_h, (r - l) / g_w, (b - t) / g_h, seen(from), seen(to), across, round / kTall, 0);
}
bool starts(unsigned char c) { return (c & 0xC0) != 0x80; }  // a character of UTF-8
size_t letters(const std::string& s) { size_t n = 0; for (const char c : s) n += starts((unsigned char)c); return n; }
std::string firstOf(const std::string& s, size_t n) { size_t i = 0; for (; i < s.size(); ++i) if (starts((unsigned char)s[i]) && !n--) break; return s.substr(0, i); }
float wide(const std::string& s, float size, int font = kPlain) {  // measured once: it takes the system some 30 microseconds
    static std::unordered_map<std::string, float> known;
    static float at = 0;
    if (at != g_h || known.size() > 3000) known.clear(), at = g_h;
    const std::string key = s + char(1) + std::to_string(int(size * 8)) + char('a' + font);
    const auto i = known.find(key);
    if (i != known.end()) return i->second;
    float w = font != kPlain && g_vh.widthIn ? g_vh.widthIn(s.c_str(), size / kTall, font) : g_vh.width ? g_vh.width(s.c_str(), size / kTall) : 0;
    w = w > 0 ? w * g_w * kTall / g_h : float(letters(s)) * size * 0.55f;
    return known[key] = w;
}
void text(const std::string& s, float x, float y, float size, uint32_t c, int align = 0, int font = kPlain) {  // y: the middle of the line; align: 0 from x, 1 around it, 2 up to it
    const float sx = px(x) / g_w, sy = px(y - size * 0.665f) / g_h;
    if (font != kPlain && g_vh.textIn) g_vh.textIn(s.c_str(), sx, sy, size / kTall, seen(c), align, font);
    else drawText(s.c_str(), sx, sy, size / kTall, seen(c), align);
}
void fitted(std::string s, float x, float y, float size, uint32_t c, int align, float most) {  // smaller if it must be, and cut in the end
    float w = wide(s, size);
    if (w > most) size = std::max(size * 0.74f, size * most / w), w = wide(s, size);
    if (w > most) {
        size_t n = letters(s);
        while (n > 3 && wide(firstOf(s, n) + "\xE2\x80\xA6", size) > most) --n;
        s = firstOf(s, n) + "\xE2\x80\xA6";
    }
    text(s, x, y, size, c, align);
}
void arrow(float x, float y, bool left, uint32_t c) {
    if (!g_vh.poly) return text(left ? "<" : ">", x, y, 16, c, 1);
    const float d = left ? -4.5f : 4.5f, p[6] = {px(x + d) / g_w, px(y) / g_h, px(x - d) / g_w, px(y - 6) / g_h, px(x - d) / g_w, px(y + 6) / g_h};
    g_vh.poly(p, 3, seen(c));
}
std::string trimmed(const std::string& s) { const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' '); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
std::vector<std::string> lines(const std::string& s, float size, float most) {  // broken at spaces, and between any two Chinese characters but before what ends a sentence
    std::vector<std::string> out;
    std::string line, word;
    const auto put = [&] { if (!line.empty() && wide(trimmed(line + word), size) > most) out.push_back(trimmed(line)), line.clear(); line += word, word.clear(); };
    for (size_t i = 0; i < s.size();) {
        const unsigned char b = (unsigned char)s[i];
        const size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        const uint32_t c = n == 3 && i + 2 < s.size() ? uint32_t(b & 15) << 12 | uint32_t(s[i + 1] & 63) << 6 | uint32_t(s[i + 2] & 63) : b;
        const bool ends = c == 0x3001 || c == 0x3002 || c == 0xFF0C || c == 0xFF1A || c == 0xFF1B || c == 0xFF01 || c == 0xFF1F || c == 0xFF09;
        if (c >= 0x2E80 && !ends) put();
        word += s.substr(i, n), i += n;
        if (c == ' ') put();
    }
    put();
    if (!trimmed(line).empty()) out.push_back(trimmed(line));
    return out;
}

// ---- its own few words ----
std::string g_language = "auto";
const char* language() {
    static const char* const windows = [] { const LANGID l = GetUserDefaultUILanguage(); return PRIMARYLANGID(l) == LANG_CHINESE && SUBLANGID(l) != SUBLANG_CHINESE_SIMPLIFIED && SUBLANGID(l) != SUBLANG_CHINESE_SINGAPORE ? "zh-TW" : "en-US"; }();
    return g_language == "auto" ? windows : g_language.c_str();
}
const char* say(const char* en, const char* zh) { return chinese(language()) ? zh : en; }

// ---- keys ----
constexpr struct { int vk; const char* name; } kNames[] = {
    {VK_DELETE, "Delete"}, {VK_INSERT, "Insert"}, {VK_HOME, "Home"}, {VK_END, "End"}, {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"}, {VK_TAB, "Tab"}, {VK_PAUSE, "Pause"}, {VK_SCROLL, "ScrollLock"}, {VK_CAPITAL, "CapsLock"},
    {VK_MULTIPLY, "Num*"}, {VK_ADD, "Num+"}, {VK_SUBTRACT, "Num-"}, {VK_DECIMAL, "Num."}, {VK_DIVIDE, "Num/"}, {VK_NUMPAD1, "Num1"}, {VK_NUMPAD3, "Num3"}, {VK_NUMPAD7, "Num7"}, {VK_NUMPAD9, "Num9"}, {VK_OEM_1, ";"},
    {VK_OEM_PLUS, "="}, {VK_OEM_COMMA, ","}, {VK_OEM_MINUS, "-"}, {VK_OEM_PERIOD, "."}, {VK_OEM_2, "/"}, {VK_OEM_4, "["}, {VK_OEM_5, "\\"}, {VK_OEM_6, "]"}, {VK_OEM_7, "'"}};
std::string nameOf(int vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    for (const auto& k : kNames) if (k.vk == vk) return k.name;
    return {};
}
int keyOf(const std::string& s) { for (int vk = 1; vk < 256 && !s.empty(); ++vk) if (!_stricmp(nameOf(vk).c_str(), s.c_str())) return vk; return 0; }
enum Act { kNone, kUp, kDown, kLeft, kRight, kEnter, kBack };
Act actOf(int vk) {
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: case VK_GAMEPAD_DPAD_UP: return kUp;
    case VK_DOWN: case VK_NUMPAD2: case VK_GAMEPAD_DPAD_DOWN: return kDown;
    case VK_LEFT: case VK_NUMPAD4: case VK_GAMEPAD_DPAD_LEFT: return kLeft;
    case VK_RIGHT: case VK_NUMPAD6: case VK_GAMEPAD_DPAD_RIGHT: return kRight;
    case VK_RETURN: case VK_NUMPAD5: case VK_GAMEPAD_A: return kEnter;
    case VK_BACK: case VK_NUMPAD0: case VK_ESCAPE: case VK_GAMEPAD_B: return kBack;
    default: return kNone;
    }
}
constexpr int kKeys[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE, VK_NUMPAD8, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD6, VK_NUMPAD5, VK_NUMPAD0};
constexpr int kPadKeys[] = {VK_GAMEPAD_DPAD_UP, VK_GAMEPAD_DPAD_DOWN, VK_GAMEPAD_DPAD_LEFT, VK_GAMEPAD_DPAD_RIGHT, VK_GAMEPAD_A, VK_GAMEPAD_B};
bool padKey(int vk) { return vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT; }
bool g_down[256] = {}, g_ours[256] = {};  // ours: pressed for the menu, so kept from the game until it's let go
std::vector<int> g_pressed;               // since the last frame
void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL up) {
    if (key == 0 || key > 255) return;
    if (!up && !wasDown && !g_down[key] && g_pressed.size() < 32) g_pressed.push_back(int(key));
    g_down[key] = !up;
    if (up) g_ours[key] = false;
}

// ---- what is on it: the pages of all mods ----
enum Kind { kHeading, kRow, kKey, kPad, kLanguage };
struct Line {
    Kind kind;
    std::string label, about;
    const ModMenuPage* page = nullptr;
    int index = 0;
    ModMenuRow r{};
    std::string unit, options;
};
modmenu::Found g_found;
std::vector<Line> g_lines;
bool g_open = false, g_waits = false, g_onPad = false, g_pad = true, g_seen = false, g_host = false, g_clash = false;  // waits: for the new key; clash: an Enhanced Gore without the shared menu, whose keys are the same
int g_key = VK_DELETE, g_sel = 0, g_top = 0, g_owner = 0, g_claim = 0, g_repeat = 0;
double g_openAt = 0, g_next = 0, g_since = 0, g_doneAt = -10, g_look = 0;
float g_selY = -1;
constexpr int kShown = 14;
int key() { return g_key == VK_DELETE && g_clash ? VK_END : g_key; }

void fill() {  // anew every frame it's open: a value may have changed another way
    g_lines.clear();
    for (const ModMenuPage* p : g_found.pages) {
        if (g_found.pages.size() > 1) g_lines.push_back({kHeading, p->title, "", p});
        for (int32_t i = 0, n = p->count(); i < n && i < 200; ++i) {
            Line l{kRow, "", "", p, i};
            l.r.size = sizeof l.r;
            if (!p->row(i, language(), &l.r) || !l.r.label) continue;
            l.label = l.r.label, l.about = l.r.about ? l.r.about : "", l.unit = l.r.unit ? l.r.unit : "", l.options = l.r.options ? l.r.options : "";
            if (l.r.kind == MODMENU_HEADING) l.kind = kHeading;
            g_lines.push_back(std::move(l));
        }
    }
    g_lines.push_back({kHeading, say("This Menu", "這個選單"), ""});
    g_lines.push_back({kKey, say("Menu Key", "選單按鍵"), say("The key that opens and closes this menu. Press Enter, then the new key.", "開關這個選單的按鍵。按 Enter，再按新的按鍵。")});
    g_lines.push_back({kPad, say("Open With a Pad", "手把也能開"), say("RB and the d-pad down together open and close this menu.", "同時按 RB 和方向鍵下，開關這個選單。")});
    g_lines.push_back({kLanguage, say("Language", "語言"), say("The language of these texts. Automatic: Windows'.", "這些文字的語言。自動：跟著 Windows。")});
    const int n = int(g_lines.size());
    g_sel = std::min(std::max(g_sel, 0), n - 1);
    while (g_lines[size_t(g_sel)].kind == kHeading) g_sel = (g_sel + 1) % n;
    g_top = std::min(g_top, std::max(0, n - kShown));
}
void look() { g_found = modmenu::find(), g_host = modmenu::mine(g_found, g_module), g_look = now() + 1; }
void checkClash() {
    const HMODULE gore = GetModuleHandleA("EnhancedGore.asi");
    g_clash = gore && !GetProcAddress(gore, "ModMenuHostV1");
}
void claim() {
    if (g_claim && g_vh.release) g_vh.release(g_claim);
    g_claim = 0;
    const int k = key();
    if (g_host && g_vh.claim) g_claim = g_vh.claim(g_module, "Enhanced Airliners", &k, 1, "opens its menu");
}
void open(bool on) {
    if (on == g_open) return;
    g_open = on, g_waits = false, g_repeat = 0;
    if (on) {
        g_openAt = now(), g_selY = -1;
        if (g_vh.push) g_owner = g_vh.push(g_module, "Enhanced Airliners", VH_BLOCK_PAD_NAV);
        if (!g_seen) g_seen = true, store("MenuSeen", "1");
    } else {
        if (g_owner && g_vh.pop) g_vh.pop(g_owner);
        g_owner = 0, g_found = {}, g_lines.clear();
    }
}
void move(int by) {
    const int n = int(g_lines.size());
    do g_sel = (g_sel + by + n) % n; while (g_lines[size_t(g_sel)].kind == kHeading);
    if (g_sel < g_top + 1) g_top = std::max(0, g_sel - 1);
    if (g_sel > g_top + kShown - 2) g_top = std::min(std::max(0, n - kShown), g_sel - kShown + 2);
    if (g_sel <= 2) g_top = 0;
}
int optionsOf(const Line& l) { return l.options.empty() ? 0 : 1 + int(std::count(l.options.begin(), l.options.end(), '\n')); }
void change(int by, bool enter) {
    const Line& l = g_lines[size_t(g_sel)];
    const ModMenuRow& r = l.r;
    if (l.kind == kRow) {
        if (r.kind == MODMENU_TOGGLE) l.page->set(l.index, !r.value);
        else if (r.kind == MODMENU_INT && !enter) {
            const int s = std::max(1, r.step), to = by > 0 ? (r.value / s + 1) * s : (r.value + s - 1) / s * s - s;  // on the steps, wherever it was
            l.page->set(l.index, std::min(r.most, std::max(r.least, to)));
        } else if (r.kind == MODMENU_LIST) { if (const int n = optionsOf(l)) l.page->set(l.index, (r.value + by + n) % n); }
        else if (r.kind == MODMENU_ACTION && enter) l.page->set(l.index, 1), g_doneAt = now();
    } else if (l.kind == kKey && enter) g_waits = true;
    else if (l.kind == kPad) g_pad = !g_pad, store("MenuPad", g_pad ? "1" : "0");
    else if (l.kind == kLanguage) {
        static const char* const all[] = {"auto", "en-US", "zh-TW"};
        int i = 0;
        for (int k = 0; k < 3; ++k) if (g_language == all[k]) i = k;
        g_language = all[(i + by + 3) % 3], store("Language", g_language);
    }
}
void act(Act a) {
    if (a == kUp || a == kDown) move(a == kUp ? -1 : 1), g_doneAt = -10;
    else if (a == kLeft || a == kRight) change(a == kLeft ? -1 : 1, false);
    else if (a == kEnter) change(1, true);
    else if (a == kBack) return open(false);
    if (g_open) fill();
}
void input() {
    const double t = now();
    std::vector<int> pressed;
    pressed.swap(g_pressed);
    const bool pad = g_pad && !g_clash, shoulder = g_down[VK_GAMEPAD_RIGHT_SHOULDER] || g_down[VK_GAMEPAD_LEFT_SHOULDER];
    for (const int vk : pressed) {
        if (g_waits) {
            const std::string name = nameOf(vk);
            const bool hooks = g_vh.hookKey && (g_vh.hookKey(0) == vk || g_vh.hookKey(1) == vk);  // the console's, the reload's
            g_ours[vk] = true;
            if (vk == VK_ESCAPE || vk == VK_GAMEPAD_B) g_waits = false;
            else if (!name.empty() && actOf(vk) == kNone && !hooks && !(vk == VK_DELETE && g_clash)) g_key = vk, store("MenuKey", name), claim(), g_waits = false;
            continue;
        }
        const bool combo = pad && vk == VK_GAMEPAD_DPAD_DOWN && g_down[VK_GAMEPAD_RIGHT_SHOULDER];
        if (vk == key() || combo) {
            if (g_open) { g_ours[vk] = true, open(false); continue; }
            if (g_vh.top && g_vh.top(nullptr, 0) > 0) continue;  // another menu has the keys
            const bool was = g_host;
            look();
            if (was != g_host) claim();
            if (!g_host) { g_found = {}; continue; }  // another mod's menu shows our page
            g_onPad = combo, g_ours[vk] = true, open(true), fill();
            continue;
        }
        const Act a = actOf(vk);
        if (!g_open || a == kNone || (padKey(vk) && shoulder)) continue;  // (a shoulder held: another menu's combo)
        g_onPad = padKey(vk), g_ours[vk] = true;
        act(a);
        g_repeat = g_open && a <= kRight ? vk : 0, g_since = t, g_next = t + 0.36;
    }
    if (g_open && !g_waits && g_repeat && g_down[g_repeat]) {
        if (t >= g_next) act(actOf(g_repeat)), g_next = t + (t - g_since > 1.8 && actOf(g_repeat) >= kLeft ? 0.03 : 0.075);
    } else g_repeat = 0;
    bool navs = g_open;  // its keys don't reach the game while it's open, nor one that was pressed for it and is still held
    for (const int vk : kKeys) if (g_open || g_ours[vk]) blockGameKey(vk);
    if (g_ours[key()]) blockGameKey(key());
    if (g_waits) blockGameInput(VH_BLOCK_KEYBOARD);
    for (const int vk : kPadKeys) navs |= g_ours[vk];
    if (navs) blockGameInput(VH_BLOCK_PAD_NAV);
    if (!g_open && g_host && pad && g_down[VK_GAMEPAD_RIGHT_SHOULDER] && g_vh.holdPad) g_vh.holdPad(g_module, "Enhanced Airliners", 0x0002);  // the d-pad down
}

// ---- the picture ----
float keyCap(const std::string& name, float x, float y, float size) {
    const float w = wide(name, size) + 12;
    box(x, y - 10, w, 20, 0xFFFFFF1E), text(name, x + w / 2, y, size, kText, 1);
    return w;
}
constexpr float kX = 44, kY = 56, kW = 520, kHeadH = 72, kRowH = 34, kTellH = 156, kFootH = 36;
std::string shown(const Line& l, int v) {
    if (l.r.kind == MODMENU_TOGGLE) return v ? say("On", "開") : say("Off", "關");
    if (l.r.kind == MODMENU_LIST) { std::stringstream s(l.options); std::string o; for (int i = 0; i <= v && std::getline(s, o); ++i) {} return o; }
    return written(v, l.r.decimals) + (l.unit.empty() ? "" : " " + l.unit);
}
void valueOf(const Line& l, float y, bool chosen) {
    const float right = kX + kW - 20, mid = right - 92;
    const bool faint = l.r.idle != 0;
    const Look k = lookOf(l.page);
    const uint32_t c = faint ? k.faint : chosen ? kText : k.soft;
    const auto turned = [&](bool on) {
        const uint32_t back = on ? (faint ? k.dark : k.main) : k.off;
        if (g_vh.gradient) fade(right - 40, y - 10, 40, 20, back, back, false, 10), fade(right - (on ? 18 : 38), y - 8, 16, 16, kText, kText, false, 8);
        else box(right - 40, y - 9, 40, 18, back), box(right - (on ? 16 : 38), y - 7, 14, 14, kText);
    };
    const auto between = [&](const std::string& s, bool less, bool more) {
        arrow(right - 178, y, true, less ? c : 0xFFFFFF22), arrow(right - 6, y, false, more ? c : 0xFFFFFF22);
        fitted(s, mid, y, 18, faint ? k.faint : kText, 1, 146);
    };
    if (l.kind == kKey) return fitted(chosen && g_waits ? say("Press the new key", "請按新的按鍵") : nameOf(key()), right, y, 18, chosen && g_waits ? k.pale : c, 2, 230);
    if (l.kind == kPad) return turned(g_pad && !g_clash);
    if (l.kind == kLanguage) return between(g_language == "auto" ? say("Automatic", "自動") : g_language == "zh-TW" ? "繁體中文" : "English", true, true);
    if (l.r.kind == MODMENU_TOGGLE) turned(l.r.value != 0);
    else if (l.r.kind == MODMENU_LIST) between(shown(l, l.r.value), true, true);
    else if (l.r.kind == MODMENU_INT) {
        between(shown(l, l.r.value), l.r.value > l.r.least, l.r.value < l.r.most);
        const float from = right - 164, length = 144, all = float(std::max(1, l.r.most - l.r.least)), at = float(l.r.value - l.r.least) / all;
        box(from, y + 13, length, 2, kTrack);
        if (at > 0) box(from, y + 13, length * at, 2, faint ? k.dark : k.main);
        box(from + length * float(l.r.standard - l.r.least) / all - 1, y + 11, 2, 6, 0xFFFFFF66);  // where it was at first
    } else if (chosen && now() - g_doneAt < 1.5) text(say("Done", "完成"), right, y, 18, kText, 2);
    else if (chosen) keyCap(g_onPad ? "A" : "Enter", right - wide(g_onPad ? "A" : "Enter", 14) - 12, y, 14);
}
void draw() {
    const double t = now();
    static double last = t;
    const float dt = float(std::min(0.1, t - last));
    last = t, g_alpha = float(std::min(1.0, 0.25 + (t - g_openAt) / 0.14));
    const Line& chosen = g_lines[size_t(g_sel)];
    turn(lookOf(chosen.page), t - g_openAt < 0.05 ? 1.f : dt);
    const int count = std::min(kShown, int(g_lines.size()));
    const float list = float(count) * kRowH, all = kHeadH + 8 + list + 8 + kTellH + kFootH;
    std::string title = chosen.page ? chosen.page->title : g_page.title;
    for (char& c : title) c = char(toupper((unsigned char)c));
    const std::string version = chosen.page ? (chosen.page->version ? chosen.page->version : "") : kVersion;
    box(kX, kY, kW, all, g_l.ground), fade(kX, kY, kW, kHeadH, g_l.headTop, g_l.headLow, false), box(kX, kY + kHeadH - 3, kW, 3, g_l.main);
    text(title, kX + 22, kY + kHeadH / 2 - 2, 44, kText, 0, kTitle);
    text(version, kX + kW - 20, kY + kHeadH / 2 + 8, 15, g_l.pale, 2);
    const float top = kY + kHeadH + 8, want = top + float(g_sel - g_top) * kRowH;
    g_selY = g_selY < 0 ? want : g_selY + (want - g_selY) * std::min(1.f, dt * 24);
    if (std::fabs(want - g_selY) < 0.5f) g_selY = want;
    fade(kX, g_selY, kW, kRowH, g_l.rowFrom, g_l.rowTo, true), box(kX, g_selY, 4, kRowH, g_l.edge);
    for (int i = 0; i < count; ++i) {
        const Line& l = g_lines[size_t(g_top + i)];
        const float y = top + (float(i) + 0.5f) * kRowH;
        if (l.kind == kHeading) {
            const float w = wide(l.label, 15.5f);
            text(l.label, kX + 22, y + 3, 15.5f, lookOf(l.page).pale), box(kX + 22 + w + 12, y + 3, kW - 42 - w - 12, 1, kHair);
            continue;
        }
        const bool is = g_top + i == g_sel, slim = l.kind == kPad || (l.kind == kRow && (l.r.kind == MODMENU_TOGGLE || l.r.kind == MODMENU_ACTION));
        fitted(l.label, kX + 22, y, 19, l.r.idle && !is ? lookOf(l.page).faint : is ? 0xFFFFFFFF : kText, 0, slim ? kW - 110 : kW - 44 - 196);
        valueOf(l, y, is);
    }
    if (int(g_lines.size()) > count) {
        const float n = float(g_lines.size());
        box(kX + kW - 4, top, 4, list, 0xFFFFFF10), box(kX + kW - 4, top + list * float(g_top) / n, 4, list * float(count) / n, g_l.main);
    }
    float y = top + list + 8, size = 16.5f;  // what the chosen one does
    box(kX, y, kW, 1, kHair);
    std::vector<std::string> told = lines(chosen.about, size, kW - 44);
    while (float(told.size()) * size * 1.33f > 112 && size > 12) size -= 0.5f, told = lines(chosen.about, size, kW - 44);
    float at = y + 12 + size * 0.665f;
    for (const std::string& s : told) text(s, kX + 22, at, size, g_l.soft), at += size * 1.33f;
    if (chosen.kind == kRow && chosen.r.kind != MODMENU_ACTION) text(say("Default: ", "預設：") + shown(chosen, chosen.r.standard), kX + 22, y + kTellH - 17, 15, g_l.faint);
    const float foot = kY + all - kFootH, m = foot + kFootH / 2;
    box(kX, foot, kW, kFootH, g_l.foot);
    const std::pair<std::string, std::string> hints[] = {{"\xE2\x86\x91\xE2\x86\x93", say("Choose", "選擇")}, {"\xE2\x86\x90\xE2\x86\x92", say("Change", "調整")}, {g_onPad ? "A" : "Enter", say("Select", "確定")}, {g_onPad ? "B" : nameOf(key()), say("Close", "關閉")}};
    float sum = 0;
    for (const auto& h : hints) sum += wide(h.first, 14) + 19 + wide(h.second, 14);
    const float gap = std::min(34.f, (kW - 40 - sum) / 3);
    float x = kX + (kW - sum - 3 * gap) / 2;
    for (const auto& h : hints) { const float w = keyCap(h.first, x, m, 14); text(h.second, x + w + 7, m, 14, g_l.soft), x += w + 7 + wide(h.second, 14) + gap; }
}
void hint() {  // which key opens it: at every start until it has been open once
    static double from = 0, there = 0;
    if (g_seen || g_open || !g_host || from < 0) return;
    const double t = now();
    if (from == 0) {
        const bool world = (ENTITY::DOES_ENTITY_EXIST(me()) & 0xFF) && !(CAM::IS_SCREEN_FADED_OUT() & 0xFF);
        there = world ? (there > 0 ? there : t) : 0;
        if (there > 0 && t - there > (g_clash ? 18 : 4)) from = t;  // (after the other one's hint, not over it)
        return;
    }
    if (t - from > 12) { from = -1; return; }
    g_alpha = float(std::max(0.0, std::min(1.0, std::min((t - from) / 0.4, (12 - t + from) / 0.8))));
    g_l = kBlueLook;
    const std::string s = chinese(language()) ? "按 " + nameOf(key()) + " 打開增強客機選單" : nameOf(key()) + " opens the Enhanced Airliners menu";
    const float w = wide(s, 20) + 56, x = (kTall * g_w / g_h - w) / 2;
    box(x, 54, w, 48, g_l.ground), box(x, 54, 4, 48, g_l.main), text(s, x + 30, 78, 20, kText);
}
void sizeOfWindow() {
    static HWND game = nullptr;
    if (!game || !IsWindow(game)) {
        game = nullptr;
        EnumWindows([](HWND h, LPARAM out) -> BOOL {
            DWORD pid = 0; wchar_t name[64] = {}; RECT r{};
            GetWindowThreadProcessId(h, &pid);
            if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameW(h, name, 64) || wcscmp(name, L"sgaWindowClass") || !GetClientRect(h, &r) || r.right < 300) return TRUE;
            *reinterpret_cast<HWND*>(out) = h;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&game));
    }
    RECT r{};
    if (game && GetClientRect(game, &r) && r.right > 0 && r.bottom > 0) g_w = float(r.right), g_h = float(r.bottom);
}
void stop() {  // unloaded: ViceHook may leave this copy in memory, so it says nothing any more
    g_gone = true;
    if (!std::exchange(g_started, false)) return;
    keyboardHandlerUnregister(onKey);
    if (g_owner && g_vh.pop) g_vh.pop(std::exchange(g_owner, 0));
}
void begin() {  // once the file has been read
    for (Row& r : g_rows) if (r.get) r.v = r.used = r.get();
    g_ready = true;
}
void run() {
    while (!g_ready) WAIT(100);
    g_vh.width = found<decltype(g_vh.width)>("getTextWidth"), g_vh.widthIn = found<decltype(g_vh.widthIn)>("getTextWidthFont"), g_vh.textIn = found<decltype(g_vh.textIn)>("drawTextFont");
    g_vh.poly = found<decltype(g_vh.poly)>("drawPoly"), g_vh.gradient = found<decltype(g_vh.gradient)>("drawGradient"), g_vh.push = found<decltype(g_vh.push)>("inputOwnerPush");
    g_vh.pop = found<decltype(g_vh.pop)>("inputOwnerPop"), g_vh.isTop = found<decltype(g_vh.isTop)>("inputOwnerIsTop"), g_vh.top = found<decltype(g_vh.top)>("inputOwnerTop");
    g_vh.holdPad = found<decltype(g_vh.holdPad)>("holdGamePad"), g_vh.claim = found<decltype(g_vh.claim)>("inputClaim"), g_vh.release = found<decltype(g_vh.release)>("inputRelease"), g_vh.hookKey = found<decltype(g_vh.hookKey)>("getHookKey");
    if (const auto f = found<void (*)(HMODULE, void (*)())>("unloadHandlerRegister")) f(g_module, stop);
    if (const int k = keyOf(stored("MenuKey", "Delete"))) g_key = k;
    g_pad = stored("MenuPad", "1") != "0", g_seen = stored("MenuSeen", "0") == "1", g_language = stored("Language", "auto");
    keyboardHandlerRegister(onKey);
    g_started = true;
    WAIT(5000);  // the other mods are there by then
    checkClash(), look(), g_found = {}, claim();
    logf("menu: %s opens it%s%s", nameOf(key()).c_str(), g_host ? "" : ", another mod's menu shows the page", g_clash ? "; an Enhanced Gore with a menu of its own is there" : "");
    while (!g_gone) {
        if (g_open || !g_seen || !g_pressed.empty()) sizeOfWindow();
        input();
        if (g_open && now() > g_look) { look(); if (!g_host) open(false), claim(); }
        if (g_open && g_owner && g_vh.isTop && !g_vh.isTop(g_owner)) open(false);
        if (g_open) fill(), draw(); else hint();
        apply();
        WAIT(0);
    }
}
}  // namespace menu
extern "C" __declspec(dllexport) const ModMenuPage* ModMenuPageV1() { return menu::g_ready && !menu::g_gone ? &menu::g_page : nullptr; }
extern "C" __declspec(dllexport) int32_t ModMenuHostV1() { return menu::g_started && !menu::g_gone ? 50 : 0; }
