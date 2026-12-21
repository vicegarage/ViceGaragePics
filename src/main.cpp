// ViceGaragePics: the player's own cars as pictures in the game's car delivery app, which otherwise lists them by name only. A VISE plugin (entry.h).
// Every saved car gets a still, taken by the game itself of a copy of the car in a small studio deep under the player, wherever they are. Stills are kept as files and
// only made again when the car has changed. Nothing is drawn over the game, no camera switches, nothing in the save is touched.
#include <map>
#include <set>
#include <thread>
#include "app.h"
#include "family.h"
#include "volume.h"

namespace {
std::string g_folder;  // where the pictures are kept

// ---- Files: "VGP1", width, height, the pixels ----
std::string fileOf(const cars::Car& c) { char n[60]; snprintf(n, sizeof(n), "%08X-%016llX.pic", c.key, static_cast<unsigned long long>(c.look)); return g_folder + n; }
bool load(const cars::Car& c, std::vector<uint32_t>& pixels) {  // found by the look alone: the same car may come back under another key
    char n[40];
    snprintf(n, sizeof(n), "*-%016llX.pic", static_cast<unsigned long long>(c.look));
    WIN32_FIND_DATAA d;
    const HANDLE h = FindFirstFileA((g_folder + n).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    FILE* f = nullptr;
    if (fopen_s(&f, (g_folder + d.cFileName).c_str(), "rb") || !f) return false;
    uint32_t head[3] = {};
    pixels.assign(static_cast<size_t>(kWidth) * kHeight, 0);
    const bool ok = fread(head, 4, 3, f) == 3 && head[0] == 0x31504756 && head[1] == kWidth && head[2] == kHeight && fread(pixels.data(), 4, pixels.size(), f) == pixels.size();
    fclose(f);
    return ok;
}
void save(const cars::Car& c, const std::vector<uint32_t>& pixels) {
    CreateDirectoryA(g_folder.c_str(), nullptr);
    // This car's older pictures go: the name starts with the car's key.
    char n[40];
    snprintf(n, sizeof(n), "%08X-*.pic", c.key);
    WIN32_FIND_DATAA d;
    if (const HANDLE h = FindFirstFileA((g_folder + n).c_str(), &d); h != INVALID_HANDLE_VALUE) {
        do DeleteFileA((g_folder + d.cFileName).c_str()); while (FindNextFileA(h, &d));
        FindClose(h);
    }
    FILE* f = nullptr;
    if (fopen_s(&f, fileOf(c).c_str(), "wb") || !f) return logf("car %08X: its picture could not be kept", c.key);
    const uint32_t head[3] = {0x31504756, kWidth, kHeight};
    fwrite(head, 4, 3, f), fwrite(pixels.data(), 4, pixels.size(), f), fclose(f);
}

// ---- The studio ----
constexpr uint64_t kPanel = 0x24C6D1CFA3E572F3ull;  // a plain door 9 x 4.8 m
// No lamps: the car is lit by our own sums (still.h). The game's lamps were dark or uneven for reasons not found, and as bright as the player's own view happened to be.
// Where the studio stands (2026-12-18): this far below the ground under the player. The detail is forced (hkWanted) and so is what the mirror may draw
// (volume.h), so the place no longer changes the picture. Not deeper: 300 and 600 m below the camera the game moved what we put there back up to the surface,
// right by the player, and the next move took the player down with it (08:49). 150 m below the camera held. Whatever is put is checked (stayed()).
constexpr float kDeep = 100, kShallower = 60, kBelowLeast = 40, kAwayMost = 200;  // the player's camera has to be this far in front of ours: the studio moves along before the picture would stop

struct Box3 { Vector3 lo, hi; };
Box3 sizeOf(uint64_t key) {  // only ever of a model that is loaded: asking for others froze the game
    alignas(16) Vector3 lo{}, hi{};
    nat::invoke<void>(0x2FAB58182347222Aull, key, reinterpret_cast<Any>(&lo), reinterpret_cast<Any>(&hi));
    return {lo, hi};
}
Vector3 turned(const Vector3& v, float pitch, float yaw) {
    const float y = v.y * std::cos(pitch) - v.z * std::sin(pitch), z = v.y * std::sin(pitch) + v.z * std::cos(pitch);
    return Vector3{v.x * std::cos(yaw) - y * std::sin(yaw), v.x * std::sin(yaw) + y * std::cos(yaw), z, 0};
}

struct Studio {
    alignas(16) Object parts[48][2] = {};
    alignas(16) Vehicle car[2] = {};
    Vector3 spot[48] = {};  // where each part stands in the room, and how it is turned
    float pitch[48] = {}, turn[48] = {};
    int n = 0;
    bool up = false;
    Vector3 mid{};
    static constexpr float yaw = 0;  // never turned: our own light is worked out for a room that stands like this
    std::map<int, std::vector<uint8_t>> empty;  // the paint layer without a car, by the camera's angle
    std::map<int, still::Layer> emptyLayer;

    Vector3 from(float x, float y, float z) const { return Vector3{mid.x + x * std::cos(yaw) - y * std::sin(yaw), mid.y + x * std::sin(yaw) + y * std::cos(yaw), mid.z + z, 0}; }
    Object add(uint64_t key, const Vector3& at) {
        const bool got = n < 48 && cars::spawnObject(key, at, &parts[n][0]);
        g_skipTime = true;
        if (!got || !parts[n][0].valid()) return {};
        const Object o = parts[n++][0];
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE), ENTITY::FREEZE_ENTITY_POSITION(o, TRUE), ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
        return o;
    }
    void place(int i) const {
        const Object o = parts[i][0];
        ENTITY::FREEZE_ENTITY_POSITION(o, FALSE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, from(spot[i].x, spot[i].y, spot[i].z), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_ROTATION(o, Vector3{pitch[i], 0, yaw + turn[i], 0}, 2, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
    }
    // The last part, so that its middle is at that place of the room.
    void put(const Box3& b, const Vector3& at, float p, float t) {
        const Vector3 c = turned(Vector3{(b.lo.x + b.hi.x) / 2, (b.lo.y + b.hi.y) / 2, (b.lo.z + b.hi.z) / 2, 0}, p, t);
        const int i = n - 1;
        spot[i] = Vector3{at.x - c.x, at.y - c.y, at.z - c.z, 0}, pitch[i] = p, turn[i] = t;
        place(i);
    }
    // depth below the ground under the player (kDeep). Neither the place nor the player's camera changes the picture any more: what the mirror may draw is
    // forced (volume.h), and so is the car's detail (hkWanted).
    Vector3 under(float depth = kDeep) const {
        const Ped me = PLAYER::PLAYER_PED_ID();
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        const float above = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, FALSE);  // on a roof: the roof's height; the studio goes below the street
        return Vector3{p.x, p.y, p.z - (above > -5 && above < 600 ? above : 0) - depth, 0};
    }
    // A car the game makes below a water surface it puts on the surface (2026-12-18 09:3x: by the player's boat, and on the beach too: the sea's water reaches
    // under the beach). WATER::GET_WATER_HEIGHT_NO_WAVES(point, &height) says whether a point lies below water (tried at the beach: under the player yes, 100 m
    // inland no). So: below the player if that is dry, else the nearest dry place up to 120 m to the side; false when there is none.
    bool dryPlace(float depth, Vector3& out) const {
        const Vector3 below = under(depth);
        static const float kRing[] = {0, 40, 80, 120};
        for (const float r : kRing)
            for (int k = 0; k < (r ? 8 : 1); k++) {
                const float a = k * kPi / 4;
                const Vector3 at{below.x + r * std::cos(a), below.y + r * std::sin(a), below.z, 0};
                alignas(16) float h[4] = {};
                if (nat::invoke<bool>(0x5D9D3FC0230C96F5ull, at, reinterpret_cast<Any>(h))) continue;
                out = at;
                return true;
            }
        return false;
    }
    // Did the game leave everything where it was put, and is the studio well below the player? false: something is wrong, said in the log.
    bool stayed(const char* when) const {
        const Vector3 me = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
        float moved = 0;
        for (int i = 0; i < n; i++) {
            const Vector3 a = ENTITY::GET_ENTITY_COORDS(parts[i][0], FALSE), b = from(spot[i].x, spot[i].y, spot[i].z);
            moved = (std::max)(moved, std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)));
        }
        if (car[0].valid()) {
            const Vector3 c = ENTITY::GET_ENTITY_COORDS(car[0], FALSE);
            moved = (std::max)(moved, (std::max)(std::hypot(c.x - mid.x, c.y - mid.y), std::fabs(c.z - mid.z - 1.5f) - 1.5f));  // the car: over the middle, 0 to 3 m up
        }
        const float below = me.z - mid.z;
        if (moved <= 1.f && below >= kBelowLeast) return true;
        logf("studio %s: NOT where it was put (moved %.1f m; %.0f m below the player)", when, moved, below);
        return false;
    }
    void aim() const {
        const float a = yaw + kPi / 4;  // from the corner at +x +y
        const Vector3 look = from(0, 0, .7f);
        camera::aim(Vector3{look.x + 6.7f * std::cos(a), look.y + 6.7f * std::sin(a), look.z + 1.4f, 0}, Vector3{look.x, look.y, look.z, 0});
    }
    // Everything to under the player again, the car too.
    // As near as the detail rule asks, but under everything: the game tells how far an object is above the ground, and for one below the ground how far the
    // ground is above it (60 m under the player on a roof 34 m up: -26.8). The roof of the studio is 4.4 m above its floor; the first panel's middle 2.15 m.
    Vector3 seen{};  // where the player's camera was when the studio was put here
    // To below the player; shallower when the game will not leave it at the usual depth. false: nowhere it stays.
    bool follow() {
        for (const float depth : {kDeep, kShallower}) {
            Vector3 to{};
            if (!dryPlace(depth, to)) { logf("studio: water everywhere near the player"); return false; }
            moveTo(to);
            for (int i = 0; i < 5; i++) camera::frame();
            if (!stayed("after a move")) continue;
            seen = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
            logf("studio %.0f m below the ground under the player, %.0f m below the player, %.0f m to the side", depth, seen.z - to.z, std::hypot(seen.x - to.x, seen.y - to.y));
            return true;
        }
        return false;
    }
    void moveTo(const Vector3& to) {
        const Vector3 was = mid;
        mid = to;
        for (int i = 0; i < n; i++) place(i);
        if (car[0].valid()) {
            const Vector3 c = ENTITY::GET_ENTITY_COORDS(car[0], FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car[0], Vector3{c.x - was.x + mid.x, c.y - was.y + mid.y, c.z - was.z + mid.z, 0}, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(car[0], yaw);
        }
        aim();
    }
    void removeCar() {
        if (car[0].valid()) VEHICLE::DELETE_VEHICLE(reinterpret_cast<Any>(&car[0]));
        car[0] = {};
    }
    void down() {
        removeCar();
        for (int i = 0; i < n; i++) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&parts[i][0]));
        n = 0, up = false;  // the empty studio's picture is kept: the studio looks the same wherever it stands, by its own light (2026-12-18)
    }
    bool build() {
        mid = under(), up = true;
        const Object first = add(kPanel, mid);
        if (!first.valid()) return logf("the game gave no panel"), false;
        const Box3 b = sizeOf(kPanel);
        const float w = b.hi.x - b.lo.x, h = b.hi.z - b.lo.z;
        int made = 0;
        const auto panel = [&](float x, float y, float z, float pitch, float turn) {
            const bool level = pitch != 0, high = z > 2.5f;
            const Object o = made ? add(kPanel, mid) : first;
            const float apart = 0.01f * (made % 11);  // no two in one plane: they would flicker where they overlap
            const Vector3 at = level ? Vector3{x, y, z + (high ? apart : -apart), 0} : turn != 0 ? Vector3{x + (x > 0 ? apart : -apart), y, z, 0} : Vector3{x, y + (y > 0 ? apart : -apart), z, 0};
            if (!o.valid()) return;
            put(b, at, pitch, turn), made++;
            (void)high;  // no panel can be stood on: a floor that could be carried the player along when the studio moved (2026-12-18 08:49)
        };
        // A room of 11 x 11 x 4.3 m. Every surface reaches past the next one, and a second layer behind it covers the first one's seams.
        const float in = 5.5f, top = 4.3f, out = 0.12f;
        for (float s : {-1.f, 1.f}) {
            for (float e : {-1.f, 1.f}) panel(e * 2.2f, s * in, 2.15f, 0, 0), panel(s * in, e * 2.2f, 2.15f, 0, kPi / 2);
            panel(0, s * (in + out), 2.15f, 0, 0), panel(s * (in + out), 0, 2.15f, 0, kPi / 2);
            panel(s * (w / 2 + 2), in + out, 2.15f, 0, 0), panel(s * (w / 2 + 2), -in - out, 2.15f, 0, 0);
            for (float k : {-1.f, 0.f, 1.f}) panel(s * 2.2f, k * 4.2f, 0, kPi / 2, 0), panel(s * 2.2f, k * 4.2f, top, kPi / 2, 0);
        }
        for (int k = 0; k < 4; k++)  // second layers of floor and roof, laid the other way
            for (float e : {-1.f, 1.f}) panel((k - 1.5f) * (h - 0.9f), e * 2.2f, -out, kPi / 2, kPi / 2), panel((k - 1.5f) * (h - 0.9f), e * 2.2f, top + out, kPi / 2, kPi / 2);
        logf("studio: %d panels", made);
        if (made <= 30 || !follow()) return down(), logf("studio taken down again"), false;
        aim();
        return true;
    }
    // Stands the car on the floor in the middle, wheels straight, dark and silent.
    void stand(const cars::Car&) {
        const Vehicle v = car[0];
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE), VEHICLE::SET_VEHICLE_LIGHTS(v, 1), VEHICLE::SET_VEHICLE_HANDBRAKE(v, TRUE);
        // Frozen at once (2026-12-18 09:3x): left free for 14 frames under the sea, the bike rose 101.75 m, up to the player's boat. Its height comes from its
        // model below, so the game's settling is not needed.
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        ENTITY::SET_ENTITY_HEADING(v, yaw);
        camera::frame();
        const Vector3 c = ENTITY::GET_ENTITY_COORDS(v, FALSE);
        // So far down the game lets no car fall onto the floor: it stays where it was made, 0.8 m above the middle of the floor. For a lifted truck with big
        // wheels that is too low, the floor hid the lower part of its tyres and they were keyed out with it (the grey Caracara, 2026-12-18). So the car's own
        // model says how far its lowest point is below its middle, and that point goes onto the floor's top (half a panel's thickness above the floor's middle).
        const uint64_t model = nat::invoke<uint64_t>(0x6DEF2C9A2589560Cull, v);  // its 64-bit model key
        const Box3 m = sizeOf(model), p = sizeOf(kPanel);
        const float floorTop = (p.hi.y - p.lo.y) / 2, lowest = m.lo.z;
        const bool sane = lowest < -0.2f && lowest > -3.f && floorTop >= 0 && floorTop < 0.5f;
        const float z = sane ? floorTop - lowest + 0.02f : (std::fabs(c.z - mid.z) < 1.8f ? c.z - mid.z : .6f);
        logf("car settled %.2f m from the middle, %.2f m up; its model reaches %.2f m below its middle and %.2f above, the floor's top is %.3f up: put %.2f m up%s",
             std::hypot(c.x - mid.x, c.y - mid.y), c.z - mid.z, -lowest, m.hi.z, floorTop, z, sane ? "" : " (the sizes looked wrong: as before)");
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, Vector3{mid.x, mid.y, mid.z + z, 0}, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(v, yaw);
        VEHICLE::SET_VEHICLE_STEER_BIAS(v, 0.f);
    }
} g_studio;

bool playing() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    return me.valid() && yes(ENTITY::DOES_ENTITY_EXIST(me)) && !yes(DLC::GET_IS_LOADING_SCREEN_ACTIVE()) && yes(CAM::IS_SCREEN_FADED_IN());
}
float away() {
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
    return std::hypot(p.x - g_studio.mid.x, p.y - g_studio.mid.y);
}
// Before every photograph: the studio comes along when the player is far from it. g_moved counts the moves.
uint32_t g_moved = 0;
bool wellPlaced() {  // the player still above it, roughly: with the detail forced, the camera's place no longer matters
    const Vector3 me = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
    return std::hypot(me.x - g_studio.mid.x, me.y - g_studio.mid.y) < kAwayMost;
}
void comeAlong() {
    if (!g_studio.up || (wellPlaced() && g_studio.stayed("before a picture"))) return;
    g_moved++;
    if (!g_studio.follow()) g_studio.down(), logf("studio taken down");
}
// Frames of the studio as it is now, while it stays where it has to be. false: it had to move, or stands wrong.
bool freshFrames(int n) {
    const uint32_t moved = g_moved;
    for (int i = 0; i < n; i++) {
        camera::frame();
        if (!wellPlaced()) return g_moved++, false;
    }
    return moved == g_moved;
}
uint32_t sumOf(const still::Layer& l) {
    uint32_t sum = 0;
    for (int y = l.height / 8; y < l.height * 7 / 8; y += 40)
        for (int x = l.width / 8; x < l.width * 7 / 8; x += 40) sum = sum * 31 + l.at(x, y);
    return sum;
}
// High up in the air the studio would be too far below for a good picture.

template <class F> void apart(const F& work) {  // on a thread of its own, the game runs on
    std::atomic<bool> done{false};
    std::thread t([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL), work(), done = true; });
    while (!done) camera::frame();
    t.join();
}
still::Layer keep(const still::Layer& l, std::vector<uint8_t>& to) {
    to.assign(l.data, l.data + static_cast<size_t>(l.pitch) * l.height);
    return {to.data(), l.width, l.height, l.pitch};
}
void waitMs(int ms) { for (const uint64_t from = GetTickCount64(); GetTickCount64() - from < static_cast<uint64_t>(ms);) camera::frame(); }

// The empty studio's paint layer: what differs from it later is the car. First the picture has to be alive: with another angle of the camera it must change.
// An old picture taken for the empty studio would put the outline of whatever was in it into every still.
bool shootEmpty(int angle) {
    if (g_studio.emptyLayer.count(angle)) return true;
    uint32_t sums[2] = {};
    const char* why = nullptr;
    for (int k = 0; k < 2 && !why; k++) {  // with another angle, then with this one
        comeAlong();
        camera::g_angle = static_cast<float>(k ? angle : angle == 36 ? 50 : 36);
        if (!freshFrames(12)) { why = "the studio would not stay behind the camera"; break; }
        if (!camera::copyLayers()) { why = "no copy of the layers"; break; }
        const still::Layer l = camera::layerOf(1);
        if (!l.data) why = "the copy holds no picture";
        else if (!wellPlaced()) why = "the studio had to move";
        else if (k < 2 && (sums[k] = sumOf(l), k) && sums[0] == sums[1]) why = "the mirror's picture stands still";
        else if (k == 1) apart([&] { g_studio.emptyLayer[angle] = keep(l, g_studio.empty[angle]); });
        camera::releaseLayers();
    }
    camera::g_angle = static_cast<float>(angle);
    if (why) logf("the empty studio: %s", why);
    return g_studio.emptyLayer.count(angle) != 0;
}

uint32_t g_lastSum = 0;
// The still of the car in the studio. When it doesn't come out, the empty studio is photographed anew where it stands now; too large for the view: with a wider one.
bool shoot(const cars::Car& c, std::vector<uint32_t>& pixels) {
    const auto emptyAgain = [&](int angle) {
        camera::g_angle = static_cast<float>(angle), g_studio.emptyLayer.erase(angle);
        ENTITY::SET_ENTITY_VISIBLE(g_studio.car[0], FALSE), waitMs(700);
        const bool ok = shootEmpty(angle);
        ENTITY::SET_ENTITY_VISIBLE(g_studio.car[0], TRUE), waitMs(700);
        return ok;
    };
    for (int attempt = 0; attempt < 4; attempt++) {
        comeAlong();
        const int angle = static_cast<int>(camera::g_angle);
        const bool fresh = freshFrames(12);
        if (!camera::copyLayers()) return logf("no copy of the car"), false;
        const bool stayed = fresh && wellPlaced();
        still::Layers l{camera::layerOf(1), camera::layerOf(2), camera::layerOf(3), camera::layerOf(4), camera::layerOf(6), static_cast<float>(angle)};
        still::Result r;
        apart([&] { r = still::cut(l, g_studio.emptyLayer[angle], kWidth, kHeight); });  // read where the card's copies are: they stay until released
        const still::Layer& paint = l.paint;
        if (!r.why && (r.car.x0 > paint.width * .45f || r.car.x1 < paint.width * .55f || r.car.y0 > paint.height * .5f || r.car.y1 < paint.height * .5f || r.car.x0 < 16 || r.car.y0 < 16)) r.why = "not where the car stands";
        if (!r.why && (r.car.x1 - r.car.x0 < paint.width / 6 || r.car.y1 - r.car.y0 < paint.height / 8)) r.why = "too small for a car";
        if (!stayed) r.why = "the studio had to move";
        const uint32_t sum = l.paint.data ? sumOf(l.paint) : 0;
        if (!r.why && sum == g_lastSum) r.why = "the same picture as the car before";  // an old one
        if (!r.why) g_lastSum = sum;
        camera::releaseLayers();
        if (!r.why) {
            logf("car %08X: picture from %d..%d x %d..%d, studio %.0f m to the side of the player", c.key, r.car.x0, r.car.x1, r.car.y0, r.car.y1, away());
            pixels = std::move(r.pixels);
            return true;
        }
        logf("car %08X: %s (%d..%d x %d..%d), studio %.0f m away, our mirror drawn %d", c.key, r.why, r.car.x0, r.car.x1, r.car.y0, r.car.y1, away(), camera::drawing());
        const bool wider = strstr(r.why, "edge") || (r.car.x1 > r.car.x0 && (r.car.x0 < 16 || r.car.y0 < 16) && r.car.x1 - r.car.x0 > paint.width / 3);
        if (attempt < 3 && !emptyAgain(wider ? 50 : angle)) return false;
    }
    return false;
}

bool show(const cars::Car& c, std::vector<uint32_t> pixels) {
    const uint64_t t = camera::textureOf(pixels);
    if (!t) return logf("car %08X: the game made no texture", c.key), false;
    AcquireSRWLockExclusive(&app::g_lock);
    app::g_pictures[c.key] = {app::nameOf(c.key), c.look, t, std::move(pixels)};
    ReleaseSRWLockExclusive(&app::g_lock);
    return app::join();
}

// A picture that came to nothing is tried again, each time a little later, for as long as it takes.
struct Again { uint64_t at = 0; int tries = 0; };
std::atomic<int> g_left{0};  // those still to be photographed because the player asked
std::map<uint32_t, Again> g_again;  // by car
void wait(uint32_t key) {
    Again& a = g_again[key];
    a.at = GetTickCount64() + (std::min)(300000, 10000 << (std::min)(a.tries, 5)), a.tries++;
}

// Cars whose picture is kept as a file only need a texture. It is made while a mirror is drawn: ours looks at nothing, far down.
void fromFiles(std::vector<cars::Car>& todo) {
    const uint64_t began = GetTickCount64();
    std::vector<std::pair<cars::Car, std::vector<uint32_t>>> kept;
    for (size_t i = 0; i < todo.size();)
        if (std::vector<uint32_t> pixels; load(todo[i], pixels)) kept.push_back({todo[i], std::move(pixels)}), todo.erase(todo.begin() + i);
        else i++;
    if (kept.empty()) return;
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
    camera::hold(), camera::aim(Vector3{p.x, p.y, p.z - 80, 0}, Vector3{p.x + .1f, p.y, p.z - 90, 0});
    camera::g_on = true;
    int n = 0;
    for (auto& k : kept) {
        if (!show(k.first, std::move(k.second))) break;
        n++;
    }
    camera::g_on = false;
    logf("%d of %d pictures from files in %llu ms", n, static_cast<int>(kept.size()), static_cast<unsigned long long>(GetTickCount64() - began));
}

constexpr uint64_t kStays = 60000;  // the studio stands this long after the last picture: the next car may come soon
uint64_t g_studioUntil = 0;

// A car just made may still change while its model and paint come in (not proven: what looked like that on 2026-12-17 may have been the camera zooming). So
// before the photograph: copies of the paint layer a second apart until two show next to no change (an unchanged studio: under 0.008 of the samples), at most 5.
bool settled() {
    std::vector<uint32_t> last, now;
    int calm = 0, copies = 0;
    float change = -1;
    for (; copies < 5 && calm < 1; copies++) {
        if (!camera::copyLayers()) return false;
        const still::Layer l = camera::layerOf(1);
        now.clear();
        if (l.data)
            for (int y = l.height / 8; y < l.height * 7 / 8; y += 16)
                for (int x = l.width / 8; x < l.width * 7 / 8; x += 16) now.push_back(l.at(x, y));
        camera::releaseLayers();
        if (now.empty()) return false;
        if (last.size() == now.size()) {
            size_t n = 0;
            for (size_t i = 0; i < now.size(); i++) n += still::differs(now[i], last[i]);
            change = static_cast<float>(n) / now.size();
            calm = change < 0.02f ? calm + 1 : 0;
        }
        last.swap(now);
        if (calm < 1) waitMs(400);  // was 900 while the studio followed the camera
    }
    logf("car settled after %d copies (last change %.4f)", copies, change);
    return true;  // a car that keeps changing is photographed all the same
}

uint64_t detailRecord(Vehicle v);
int detailLevel(Vehicle v);
// Forcing the detail (2026-12-18). The car's update (0x3D43BD0) asks 0x4E6F7B0(record, the car's object, distance, scale) for the level it wants: the number
// of the model's own distance steps the car is past, 0 the nearest. It keeps that between a global least level and 4 (+0x4B0), and then steps the level it
// draws (+0x4AC, read from [0x4E34680(id) +0x10] +0xC4) one at a time towards it. Found with a hardware watch on +0x4AC (probe13): the only game code that
// changed it is at 0x3D44A47. The hook answers 0 for the one car in g_forced (its object) and asks the game for every other car.
std::atomic<uint64_t> g_forced{0};
using Wanted = int (*)(uint64_t, uint64_t, float, float);
Wanted g_wanted = nullptr;
int hkWanted(uint64_t record, uint64_t object, float distance, float scale) { return object && object == g_forced ? 0 : g_wanted(record, object, distance, scale); }
uint64_t objectOf(Vehicle v) {
    alignas(16) Vehicle h = v;
    return game<uint64_t>(0xD35050, &h);
}
void make(const std::vector<cars::Car>& missing) {
    const uint64_t began = GetTickCount64();
    const Times before = g_times;
    g_times = {};
    camera::hold(), camera::g_angle = 36;
    camera::g_on = true;
    int made = 0;
    if (!missing.empty()) {
        const bool stood = g_studio.up;
        if (stood) comeAlong();
        if (stood || g_studio.build()) {
            waitMs(stood || g_studio.emptyLayer.count(36) ? 300 : 2500);  // the walls come in; with a picture of the empty studio already kept, the car's own wait covers that
            if (!shootEmpty(36)) for (const cars::Car& c : missing) wait(c.key);
            else
                for (const cars::Car& c : missing) {
                    comeAlong();
                    if (!g_studio.up) { for (const cars::Car& w : missing) wait(w.key); break; }
                    camera::g_angle = 36;
                    const uint64_t from = GetTickCount64();
                    std::vector<uint32_t> pixels;
                    bool ok = cars::spawn(c, g_studio.from(0, 0, .8f), g_studio.yaw, &g_studio.car[0]);
                    if (ok) {
                        g_forced = objectOf(g_studio.car[0]);  // its own model, however far the player is
                        g_studio.stand(c);
                        // Until it is drawn at its own model (level 1 or 0: it steps towards the forced 0 a level at a time, and the model has to come in), 3 s at
                        // most. Waiting for 0 itself cost the full 3 s for every car (2026-12-18 10:23): they stay at 1, which is already the car's own model.
                        const uint64_t asked = GetTickCount64();
                        int level = detailLevel(g_studio.car[0]);
                        while ((level < 0 || level > 1) && GetTickCount64() - asked < 3000) camera::frame(), level = detailLevel(g_studio.car[0]);
                        logf("car %08X: at detail level %d after %llu ms", c.key, level, static_cast<unsigned long long>(GetTickCount64() - asked));
                        ok = g_studio.stayed("with the car") && settled();
                        if (ok) {  // never a picture of the simple model
                            const int drawn = detailLevel(g_studio.car[0]);
                            if (drawn > 2) logf("car %08X is drawn at detail level %d: the simple model, no picture now", c.key, drawn);
                            ok = drawn >= 0 && drawn <= 2;
                        }
                        ok = ok && shoot(c, pixels) && show(c, pixels);
                        if (ok) save(c, pixels), g_again.erase(c.key), made++, g_left -= g_left > 0;
                    }
                    if (!ok) wait(c.key);
                    g_forced = 0;
                    g_studio.removeCar();
                    for (int i = 0; i < 8; i++) camera::frame();
                    logf("car %08X: %s in %llu ms", c.key, ok ? "done" : "no picture", static_cast<unsigned long long>(GetTickCount64() - from));
                }
        }
        g_studioUntil = GetTickCount64() + kStays;
    }
    camera::g_on = false;
    logf("done: %d of %d made in %llu ms, interior %d, speed %.0f. Before: %s. During: %s", made, static_cast<int>(missing.size()), static_cast<unsigned long long>(GetTickCount64() - began), INTERIOR::GET_INTERIOR_FROM_ENTITY(PLAYER::PLAYER_PED_ID()), ENTITY::GET_ENTITY_SPEED(PLAYER::PLAYER_PED_ID()), before.text().c_str(), g_times.text().c_str());
    g_times = {};
}

void sayWhatTheAppDid() {
    static uint32_t last = 0;
    static bool saidFar = false;
    if (!saidFar && app::g_far[0]) {
        saidFar = true;
        logf("app: a list was left alone for where it lies: page %llX, list %llX, array %llX", static_cast<unsigned long long>(app::g_far[0]), static_cast<unsigned long long>(app::g_far[1]),
             static_cast<unsigned long long>(app::g_far[2]));
    }
    const auto& s = app::g_seen;
    const uint32_t now = s.rows + s.images;
    if (now == last) return;
    last = now;
    const auto& f = app::g_found;
    logf("app: %u rows, %u got a picture, %u did not (row %u, car %X), search %.2f ms; %u images, %u rows grown, %u without a row yet; pages matched by the car lists %u, "
         "by the order of the opening before %u, not at all %u", s.rows.load(), s.given.load(), s.odd.load(), app::g_oddRow.load(), app::g_oddWhy.load(),
         app::g_searchMs.load(), s.images.load(), s.grown.load(), s.alone.load(), f.atPage.load(), f.before.load(), f.none.load());
    AcquireSRWLockExclusive(&app::g_rowNoteLock);
    std::string rows;
    rows.swap(app::g_rowNote);
    ReleaseSRWLockExclusive(&app::g_rowNoteLock);
    if (!rows.empty()) logf("app rows:%s", rows.substr(0, 450).c_str());
}

// ---- How detailed the car in the studio is drawn ----
// The car's record that VEHICLE::IS_VEHICLE_HIGH_DETAIL reads: 0x4E68150(object +0x9C).
uint64_t detailRecord(Vehicle v) {
    alignas(16) Vehicle h = v;
    const uint64_t e = game<uint64_t>(0xD35050, &h);
    if (!e || !readable(e + 0x9C, 4)) return 0;
    return game<uint64_t>(0x4E68150, *reinterpret_cast<uint32_t*>(e + 0x9C));
}
// The level it is drawn at, +0x4AC of that record. Measured with the bike: 1 at 14 m, 2 at 24 and 34 m, 3 from 44 m (view 50 degrees); in the pictures
// 1 and 2 are its own model, 3 the simple one. 0 only when forced. -1: no record.
int detailLevel(Vehicle v) {
    const uint64_t r = detailRecord(v);
    return r && readable(r + 0x4AC, 4) ? *reinterpret_cast<int32_t*>(r + 0x4AC) : -1;
}

// ---- The section in the menu of the ViceGarage family (family.h) ----
namespace menu {
std::atomic<int> g_cars{-1};  // the player's cars, -1 as long as they aren't known
std::atomic<bool> g_asked{false};
int32_t rows(family::Row* out, int32_t room) {
    if (room < 1) return 0;
    family::Row& r = out[0] = {sizeof(family::Row)};
    const int cars = g_cars, left = g_left;
    snprintf(r.label, sizeof(r.label), "Take all pictures again");
    if (g_asked || left > 0) {
        if (g_asked) snprintf(r.state, sizeof(r.state), "Starts when you are back");
        else snprintf(r.state, sizeof(r.state), "%d still to do", left);
        snprintf(r.note, sizeof(r.note), "The pictures are taken while you play, outdoors. Each old one stays until its new one is done.");
        return 1;
    }
    if (cars >= 0) snprintf(r.state, sizeof(r.state), cars == 1 ? "%d car" : "%d cars", cars);
    snprintf(r.note, sizeof(r.note), "For when a car in the delivery app doesn't look as it does now. The pictures are taken while you play, outdoors.");
    if (cars <= 0) return 1;
    r.does = family::kCanSelect;
    snprintf(r.select, sizeof(r.select), "take them");
    snprintf(r.ask, sizeof(r.ask), "Take new pictures of all your cars?");
    return 1;
}
void press(int32_t, int32_t) { g_asked = true; }
family::Section g_section{sizeof(family::Section), 10, "ViceGaragePics", "", rows, press};
}  // namespace menu

namespace events {
std::atomic<uint32_t> g_why{0};  // 1 the start, 2 a save was loaded, 4 a car's look was stored, 8 a car was linked to its owner (registered, delivered, put away), 16 the player asked for all anew
std::atomic<uint64_t> g_at{0};
void happened(uint32_t what) { g_at = GetTickCount64(), g_why |= what; }

constexpr uint32_t kSaveLoaded = 0x288F130, kLookStored = 0x1C729D0, kLinked = 0x3E96110;
constexpr CodeSum kSaveCode{kSaveLoaded, 10, 0x1CACC216594B0851ull}, kLookCode{kLookStored, 12, 0x045AA609D2BDB0DEull}, kLinkedCode{kLinked, 9, 0xAADE2A0778F4436Dull};
using Three = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
Three g_saveLoaded, g_lookStored, g_linked;
uint64_t hkSaveLoaded(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { const uint64_t r = g_saveLoaded(a, b, c, d); happened(2); return r; }
uint64_t hkLookStored(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { const uint64_t r = g_lookStored(a, b, c, d); happened(4); return r; }
uint64_t hkLinked(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { const uint64_t r = g_linked(a, b, c, d); happened(8); return r; }

void install() {
    const auto one = [](const CodeSum& code, Three hook, Three* real, const char* what) {
        const char* why = !codeIs(code) ? "the game's code is not what was expected" : host::hook(code.at, reinterpret_cast<void*>(hook), reinterpret_cast<void**>(real));
        if (why) logf("%s: not hooked: %s", what, why);
    };
    one(kSaveCode, hkSaveLoaded, &g_saveLoaded, "a loaded save");
    one(kLookCode, hkLookStored, &g_lookStored, "a stored look");
    one(kLinkedCode, hkLinked, &g_linked, "a registered car");
    constexpr CodeSum kWantedCode{0x4E6F7B0, 19, 0x1721E682A2F2DB37ull};
    const char* why = !codeIs(kWantedCode) ? "the game's code is not what was expected" : host::hook(0x4E6F7B0, reinterpret_cast<void*>(hkWanted), reinterpret_cast<void**>(&g_wanted));
    if (why) logf("the detail level: not hooked: %s", why);
}
}  // namespace events

void script() {
    while (host::gameBuild() != kBuild) host::wait(1000);
    g_base = host::gameBase();
    logf("%s loaded, pictures in %s", entry::mod.version, g_folder.c_str());
    if (!g_base || !camera::codeAsExpected() || !camera::install()) return (void)logf("nothing was changed in the game");
    if (!app::install()) return;
    events::install();
    if (!volume::install()) logf("the mirror's volume: not hooked");
    logf("ready");
    events::g_why = 1;  // the plugin may be loaded in the middle of a game
    uint64_t again = 0;  // when a picture that came to nothing is due
    std::vector<uint32_t> anew;  // the cars to be photographed though their picture is right
    for (;; frame()) {
        family::keep();
        if (menu::g_asked.exchange(false)) {
            for (const cars::Car& c : cars::all())
                if (std::find(anew.begin(), anew.end(), c.key) == anew.end()) anew.push_back(c.key);
            g_left = static_cast<int>(anew.size());
            events::happened(16);
        }
        const uint64_t now = GetTickCount64();
        // Before the plugin is loaded anew (tests only) it has to take its studio down: nothing can be removed once it is unloaded, and the panels of a dozen
        // studios left behind filled one of the game's pools (the game stopped, 2026-12-17). A file named "stop" asks for it; the answer is in the log.
        static uint32_t turn = 0;
        if (++turn % 20 == 0 && GetFileAttributesA((g_folder + "stop").c_str()) != INVALID_FILE_ATTRIBUTES) {
            g_studio.down(), camera::g_on = false;
            DeleteFileA((g_folder + "stop").c_str());
            logf("stopped: nothing of ours is left in the world");
            for (;;) frame();
        }
        if (g_studio.up && now > g_studioUntil) g_studio.down(), logf("studio removed");
        static uint64_t looked = 0;  // while it stands: still where it was put, and the player still above it?
        if (g_studio.up && now - looked > 2000) {
            looked = now;
            if (!wellPlaced() || !g_studio.stayed("standing")) g_studio.down(), logf("studio taken down");
        }
        const bool due = again && now >= again;
        sayWhatTheAppDid();
        if (app::g_lost.exchange(false)) events::happened(1);
        if (!events::g_why && !due) continue;
        if (now - events::g_at < 1500 || !playing()) continue;  // a moment for the game to finish what it is at
        // Not inside a building: in the mod shop the mirror was not drawn at all, twice ("the mirror's picture stands still", 2026-12-18 09:13), and the game
        // stores looks there while the player still chooses. So the picture waits until they are out, and then shows the look they left with.
        // (The user, the same day: mirrors were found not to work indoors before; take it as so for every building.)
        // Nor where there is water under the player everywhere near (dryPlace: the game puts a car made below water on the surface, by the player).
        static bool saidInside = false;
        const Ped me = PLAYER::PLAYER_PED_ID();
        Vector3 dry{};
        const bool inside = INTERIOR::GET_INTERIOR_FROM_ENTITY(me) != 0;
        const bool wet = !inside && !g_studio.up && !g_studio.dryPlace(kDeep, dry);
        if (inside || wet) {
            if (!saidInside) saidInside = true, logf("something is due, but the player is %s: waiting", inside ? "inside a building" : "where there is water everywhere below");
            continue;
        }
        saidInside = false;
        // Something is due: at once, whatever the player does (the user, 2026-12-18: the hooks say when, and a picture started at registration should be done
        // before they drive off). Waiting for the player to stand still was for a studio that had to follow the camera; it now stands below the player.
        const uint32_t why = events::g_why.exchange(0);
        again = 0;
        if (!app::iconSet()) { events::g_at = now, events::g_why |= why | 1; continue; }
        if (!app::g_pictures.empty() && !app::setStillOurs()) {  // the game loaded its icons anew
            logf("the icon set was loaded again");
            AcquireSRWLockExclusive(&app::g_lock), app::g_pictures.clear(), ReleaseSRWLockExclusive(&app::g_lock);
            app::g_set = {};
        }
        LARGE_INTEGER t0, t1, rate;
        QueryPerformanceCounter(&t0);
        std::vector<cars::Car> todo;
        std::map<uint32_t, std::string> because;  // why each car of todo is in it, for the log
        static std::map<uint32_t, cars::LookParts> seenParts;  // each car's look as it was made of the last time, to say what changed
        int known = 0;
        std::set<uint32_t> seenNow;
        // Only a stored look, or a retry: who owns what can't have changed, so the kept keys do (issue #3: the walk was a 45 ms stutter every 30 s).
        const bool ownersMayChange = (why & (1 | 2 | 8 | 16)) != 0;
        for (const cars::Car& c : cars::all(ownersMayChange)) {
            known++, seenNow.insert(c.key);
            const auto p = app::g_pictures.find(c.key);
            const bool asked = std::find(anew.begin(), anew.end(), c.key) != anew.end();
            if (p == app::g_pictures.end() || p->second.look != c.look || asked) {
                todo.push_back(c);
                char b[80];
                if (p == app::g_pictures.end()) snprintf(b, sizeof(b), "it has no picture yet");
                else if (p->second.look == c.look) snprintf(b, sizeof(b), "the player asked");
                else snprintf(b, sizeof(b), "its look changed from %016llX to %016llX", static_cast<unsigned long long>(p->second.look), static_cast<unsigned long long>(c.look));
                because[c.key] = b;
                if (const auto w = seenParts.find(c.key); p != app::g_pictures.end() && p->second.look != c.look && w != seenParts.end()) {  // which of it changed
                    const cars::LookParts& o = w->second;
                    const cars::LookParts& m = c.made;
                    std::string d;
                    char t[160];
                    if (o.base != m.base) snprintf(t, sizeof(t), " model %08X->%08X;", o.base, m.base), d += t;
                    if (o.second != m.second) snprintf(t, sizeof(t), " second %08X->%08X;", o.second, m.second), d += t;
                    if (o.seed != m.seed) snprintf(t, sizeof(t), " seed %u->%u;", o.seed, m.seed), d += t;
                    if (o.plated != m.plated || memcmp(o.plate, m.plate, 8)) snprintf(t, sizeof(t), " plate '%.8s'(%d)->'%.8s'(%d);", o.plate, o.plated, m.plate, m.plated), d += t;
                    if (o.parts != m.parts) {
                        snprintf(t, sizeof(t), " parts %zu->%zu:", o.parts.size(), m.parts.size()), d += t;
                        int shown = 0;
                        for (size_t i = 0; i < (std::max)(o.parts.size(), m.parts.size()) && shown < 12; i++) {
                            const uint32_t a = i < o.parts.size() ? o.parts[i] : 0, z = i < m.parts.size() ? m.parts[i] : 0;
                            if (a != z) snprintf(t, sizeof(t), " [%zu] %08X->%08X", i, a, z), d += t, shown++;
                        }
                    }
                    logf("car %08X's look changed in:%s", c.key, d.empty() ? " nothing that is looked at (the picture's version?)" : d.c_str());
                }
            }
            seenParts[c.key] = c.made;
        }
        if (known) {  // a car sold, or another save loaded, before its turn
            anew.erase(std::remove_if(anew.begin(), anew.end(), [&](uint32_t key) { return !seenNow.count(key); }), anew.end());
            g_left = static_cast<int>(anew.size());
        }
        menu::g_cars = known;
        QueryPerformanceCounter(&t1), QueryPerformanceFrequency(&rate);
        if (why != 8 || !todo.empty())
            logf("check because of%s%s%s%s%s%s: %d cars, %d without their picture, %.2f ms", why & 1 ? " the start" : "", why & 2 ? " a loaded save" : "", why & 4 ? " a stored look" : "", why & 8 ? " a car linked to its owner" : "", why & 16 ? " the menu" : "", due ? " an earlier try" : "", known,
                static_cast<int>(todo.size()), (t1.QuadPart - t0.QuadPart) * 1000.0 / rate.QuadPart);
        if (todo.empty()) continue;
        std::vector<cars::Car> asked_;
        for (size_t i = 0; i < todo.size();)  // not from their files: those have the old pictures
            if (app::g_pictures.count(todo[i].key) && std::find(anew.begin(), anew.end(), todo[i].key) != anew.end()) asked_.push_back(todo[i]), todo.erase(todo.begin() + i);
            else i++;
        fromFiles(todo);
        todo.insert(todo.end(), asked_.begin(), asked_.end());
        // A copy of a saved car needs one of the game's 8 presets (cars.h). When something has taken all of them (seen 2026-12-18: the game's own car flows,
        // never given back), nothing can be made: no studio, no tries, until one is free again; the next event looks again.
        static bool saidFull = false;
        if (!todo.empty() && cars::presetsTaken() >= cars::presets()) {
            if (!saidFull) saidFull = true, logf("all %d of the game's presets for making a saved car are taken: no pictures until one is free", cars::presets());
            continue;
        }
        saidFull = false;
        // Every photograph asked for, with why and how often it has been asked for since the plugin started (the user, 2026-12-18: to see it is not too often).
        static std::map<uint32_t, int> asked;
        for (const cars::Car& c : todo) logf("photograph wanted: car %08X, look %016llX, because %s; asked for %d times since the start", c.key, static_cast<unsigned long long>(c.look), because[c.key].c_str(), ++asked[c.key]);
        std::vector<cars::Car> ready;
        for (const cars::Car& c : todo)
            if (const auto w = g_again.find(c.key); w == g_again.end() || w->second.at <= GetTickCount64() || why) ready.push_back(c);
        if (!ready.empty()) make(ready);
        for (const cars::Car& c : ready)  // one that failed is tried again with the others
            if (!g_again.count(c.key)) anew.erase(std::remove(anew.begin(), anew.end(), c.key), anew.end());
        g_left = static_cast<int>(anew.size());
        for (const cars::Car& c : todo)
            if (const auto w = g_again.find(c.key); w != g_again.end()) again = again ? (std::min)(again, w->second.at) : w->second.at;
    }
}
}  // namespace

// One file for two loaders (src/entry.h). The pictures are kept beside the plugin: VISE runs a copy of it out of a folder
// ".vise-hot" below its plugins folder, so that folder is stepped out of.
const char* start() {
    char p[MAX_PATH] = {};
    GetModuleFileNameA(entry::module(), p, MAX_PATH);
    std::string folder(p);
    folder = folder.substr(0, folder.find_last_of('\\'));
    const std::string hot = "\\.vise-hot";
    if (folder.size() > hot.size() && !_stricmp(folder.c_str() + folder.size() - hot.size(), hot.c_str())) folder.resize(folder.size() - hot.size());
    g_folder = folder + "\\ViceGaragePics\\";
    snprintf(menu::g_section.version, sizeof(menu::g_section.version), "%s", entry::mod.version);
    family::join(&menu::g_section);
    return nullptr;
}
void stop() {
    family::leave();
    camera::g_on = false;
    if (camera::g_hooked) Sleep(150), app::leave(), app::uninstall(), camera::putBack(), Sleep(100);
}

const entry::Mod entry::mod{"ViceGaragePics", "0.3.0", start, stop, script};
