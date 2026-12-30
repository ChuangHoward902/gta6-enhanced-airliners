// People in the cabin of the big airliner (the 747, model jet). The game knows only two seats in it, the pilots', so the others are fixed to the seats of its cabin, which were found by looking
// down from under the bins every 8 cm. There are 108 on the main deck. A plugin may have 120 people at once (the game's limit for what one script owns; the whole world has room for 600), and
// the fire brigade's crews are among those.
constexpr uint64_t kJumbo = 0x719E595BD68E4625ull;
struct Seat { float x, y, z; };
std::vector<Seat> allSeats() {
    std::vector<Seat> s;
    for (float side : {-1.f, 1.f}) {
        for (float y : {-11.0f, -10.1f, -9.1f, -8.1f, -7.1f, -1.8f, -0.7f, 0.2f, 1.2f, 2.2f, 3.2f, 4.2f}) for (float x : {1.2f, 1.86f, 2.55f}) s.push_back({side * x, y, -4.39f});
        for (float y : {-16.0f, -15.0f, -14.0f, -13.0f, -12.1f}) for (float x : {1.2f, 1.86f}) s.push_back({side * x, y, -4.39f});
        for (float y : {8.2f, 10.3f, 12.3f, 14.4f}) for (float x : {1.15f, 2.25f}) s.push_back({side * x, y, -4.42f});
    }
    return s;
}
// Who sits where: in every row one, in some two, on either side of the aisle; two fifths of them in the business class, as far as it has room; the rest only when there are more than that.
std::vector<Seat> seatsFor(int n, unsigned seed) {
    std::mt19937 dice(seed);
    std::vector<Seat> all = allSeats(), first, second, wide, rest;
    std::shuffle(all.begin(), all.end(), dice);
    std::map<float, float> rows;  // which side is taken
    for (const Seat& s : all) {
        if (s.y > 8.f) wide.push_back(s);
        else if (!rows.count(s.y)) rows[s.y] = s.x, first.push_back(s);
    }
    for (const Seat& s : all) if (s.y < 8.f) {
        float& side = rows[s.y];
        if (side == s.x) continue;
        if (side != 0 && side * s.x < 0) side = 0, second.push_back(s);
        else rest.push_back(s);
    }
    const int business = std::min(int(wide.size()), (2 * n + 4) / 5);
    std::vector<Seat> out;
    for (const std::vector<Seat>* v : {&first, &second, &rest}) for (const Seat& s : *v) if (int(out.size()) < n - business) out.push_back(s);
    out.insert(out.end(), wide.begin(), wide.begin() + business);
    std::shuffle(out.begin(), out.end(), dice);
    return out;
}
struct Sitter { Entity who{}; Seat seat{}; bool seen = true; };
std::vector<Sitter> g_sitters;
Entity g_seated{};  // the aircraft they sit in
float g_sit[4] = {0, 0.25f, 0, 0};  // where on the seat, and turned how much: tried out in the game
uint32_t g_sitHow = 0;
void sitDown(Sitter& s, const Entity& v) {
    static const uint32_t kHow[] = {0xCE2530B4u, 0xCE2530B4u, 0xCE2530B4u, 0x6826476Fu};  // sitting still; one in four asleep. The common way of sitting on a chair (0x3168E410) also makes them count money or hold a phone
    const float turn = g_sit[3] * 57.2958f;
    ENTITY::ATTACH_ENTITY_TO_ENTITY(s.who, v, 0, V(s.seat.x + g_sit[0], s.seat.y + g_sit[1], s.seat.z + g_sit[2]), V(0, 0, turn), FALSE, FALSE, FALSE, FALSE, 2);
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(s.who, Hash(g_sitHow ? g_sitHow : kHow[rand() % std::size(kHow)]), -1, FALSE, 0, -1.f, FALSE);
}
void clearSeats() {
    for (Sitter& s : g_sitters) if (ENTITY::DOES_ENTITY_EXIST(s.who)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&s.who));
    g_sitters.clear();
}
void leaveSeats() { clearSeats(), g_seated = {}; }
void passengers() {
    static const uint64_t kWho[] = {0xF6D07DE836D2458Bull, 0x7A6604249727B63Full, 0x57E4F75D5A2B348Aull, 0x7834B50D7FF3A5D5ull, 0x1B71C0464B576133ull, 0x70831D2253DB2CA9ull, 0x18D8BBD5CD2EBEB3ull, 0xFD8BE3600D59CC8Bull};  // holidaymakers: few models, as each one takes memory
    std::vector<Seat> seats;
    unsigned seed = 1;
    bool flown = false;
    Vector3 parked{};      // where it stands
    double still = 0;      // since when
    Entity rests{};        // whose rest that is
    while (true) {
        WAIT(150);
        if (g_reseat) g_reseat = false, leaveSeats();
        if (!g_set.on || g_set.passengers <= 0) { if (!g_sitters.empty()) leaveSeats(); WAIT(500); continue; }
        const Vector3 you = pos(me());
        // While you're at the controls of an aircraft, whichever, they're away, and what they cost with them.
        bool flying = false;
        for (const Craft& c : g_craft) if (c.alive && len(pos(c.v) - you) < 60.f && ENTITY::DOES_ENTITY_EXIST(c.v)) flying |= same(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1), me());
        if (flying != flown) flown = flying, logf("passengers: you're %s the controls", flying ? "at" : "no longer at");
        if (flying) { if (!g_sitters.empty() || g_seated.a || g_seated.b) leaveSeats(); WAIT(350); continue; }
        // The way they sit holds them where they are in the world, fixed to it or not: an aircraft that rolled off left all forty of them sitting in the air. So they're only there while it stands.
        if ((g_seated.a || g_seated.b) && ENTITY::DOES_ENTITY_EXIST(g_seated) && len(pos(g_seated) - parked) > 0.4f) {
            if (!g_sitters.empty()) logf("passengers: it moves, %zu are away", g_sitters.size());
            leaveSeats();
        }
        if (g_seated.a || g_seated.b) {
            if (!ENTITY::DOES_ENTITY_EXIST(g_seated) || len(pos(g_seated) - you) > 150.f || int(g_sitters.size()) > g_set.passengers) { leaveSeats(); continue; }
        } else {
            float least = 90.f;
            for (const Craft& c : g_craft) if (c.alive && !c.burning && !c.smoulder && ENTITY::DOES_ENTITY_EXIST(c.v) && modelOf(c.v) == kJumbo) if (const float d = len(pos(c.v) - you); d < least) least = d, g_seated = c.v;
            if (!(g_seated.a || g_seated.b)) { WAIT(350); continue; }
            const Vector3 at = pos(g_seated);
            if (!same(rests, g_seated) || len(at - parked) > 0.1f) rests = g_seated, parked = at, still = now();
            if (now() - still < 3) { g_seated = {}; continue; }
            seed = unsigned(rand());
        }
        if (g_sitters.empty()) seats = seatsFor(g_set.passengers, seed);
        const Vector3 eye = CAM::GET_FINAL_RENDERED_CAM_COORD();  // half of what they cost is drawing them: from far only those at the windows are
        for (Sitter& s : g_sitters) if (ENTITY::DOES_ENTITY_EXIST(s.who)) {
            const float d = len(pos(s.who) - eye);
            const bool see = d < 24.f || (std::fabs(s.seat.x) > 2.f && d < 80.f);
            if (see != s.seen) s.seen = see, ENTITY::SET_ENTITY_VISIBLE(s.who, see);
        }
        bool whole = false;  // nobody gets in once it burns
        for (const Craft& c : g_craft) if (same(c.v, g_seated)) whole = c.alive && !c.burning && !c.smoulder;
        if (!whole || g_sitters.size() >= seats.size()) { WAIT(300); continue; }
        int mine = 0, most = 120;
        if (scriptSpawnCount(VH_WORLD_PEDS, &mine, &most) && mine >= most - 30) { WAIT(1000); continue; }  // the crews of the fire engines and ambulances need some of these, too
        Sitter s;
        s.seat = seats[g_sitters.size()];
        const Entity v = g_seated;
        if (!makePed(kWho[g_sitters.size() % std::size(kWho)], ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, V(s.seat.x, s.seat.y, s.seat.z + 0.5f)), ENTITY::GET_ENTITY_HEADING(v), &s.who)) { WAIT(2000); continue; }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(s.who, TRUE, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(s.who, TRUE), PED::SET_PED_KEEP_TASK(s.who, TRUE);
        ENTITY::SET_ENTITY_COMPLETELY_DISABLE_COLLISION(s.who, FALSE, FALSE);
        sitDown(s, v);
        g_sitters.push_back(s);
        if (g_sitters.size() == seats.size()) logf("passengers: %zu are seated", g_sitters.size());
    }
}
// The cabin burns out: whoever sits in it dies where they sit.
void cabinDies(const Entity& v) {
    if (same(v, g_seated)) for (Sitter& s : g_sitters) if (ENTITY::DOES_ENTITY_EXIST(s.who)) ENTITY::SET_ENTITY_HEALTH(s.who, 0, Entity{}, FALSE, FALSE);
}
