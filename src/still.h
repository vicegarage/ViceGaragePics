// A still of a car with a see-through background, out of two photographs of the same studio: one with the car, one without.
// What differs in the layer of paint colours (which no light touches) is the car. Its light is worked out here, from the layers the game draws before any light.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace still {
// A picture as the card gave it: 4 bytes a pixel.
struct Layer {
    const uint8_t* data = nullptr;
    int width = 0, height = 0, pitch = 0;
    uint32_t at(int x, int y) const { return *reinterpret_cast<const uint32_t*>(data + static_cast<size_t>(y) * pitch + static_cast<size_t>(x) * 4); }
};
struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
struct Result {
    std::vector<uint32_t> pixels;  // width x height, red in the lowest byte, alpha in the highest
    int width = 0, height = 0;
    Box car;
    float light[3] = {};
    const char* why = nullptr;  // set when there is no picture
};

constexpr int kBlock = 4, kDiffers = 6;

inline float smallFloat(uint32_t v, int bits) {
    const int e = static_cast<int>(v >> bits) & 31;
    const float f = static_cast<float>(v & ((1u << bits) - 1)) / static_cast<float>(1 << bits);
    return e ? std::ldexp(1 + f, e - 15) : std::ldexp(f, -14);
}
inline void decode(uint32_t v, float* c) { c[0] = smallFloat(v & 2047, 6), c[1] = smallFloat((v >> 11) & 2047, 6), c[2] = smallFloat(v >> 22, 5); }  // R11G11B10
inline float linear(int b) { const float c = b / 255.0f; return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f); }
inline int encode(float c) {
    c = c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - .055f;
    return static_cast<int>(std::clamp(c, 0.0f, 1.0f) * 255 + .5f);
}
inline bool differs(uint32_t a, uint32_t b) {
    for (int s = 0; s < 32; s += 8)
        if (std::abs(static_cast<int>(a >> s & 255) - static_cast<int>(b >> s & 255)) > kDiffers) return true;
    return false;
}

// The largest connected piece of m, with its holes closed.
inline std::vector<uint8_t> solidPiece(const std::vector<uint8_t>& m, int w, int h) {
    std::vector<int> mark(m.size(), 0), stack;
    int best = 0, piece = 0;
    size_t most = 0;
    const auto flood = [&](int from, int as, const auto& open) {
        size_t n = 0;
        stack.assign(1, from), mark[from] = as;
        while (!stack.empty()) {
            const int i = stack.back(), x = i % w, y = i / w;
            stack.pop_back(), n++;
            const int next[4] = {x ? i - 1 : -1, x + 1 < w ? i + 1 : -1, y ? i - w : -1, y + 1 < h ? i + w : -1};
            for (int k : next)
                if (k >= 0 && !mark[k] && open(k)) mark[k] = as, stack.push_back(k);
        }
        return n;
    };
    for (int i = 0; i < w * h; i++)
        if (m[i] && !mark[i])
            if (const size_t n = flood(i, ++piece, [&](int k) { return m[k] != 0; }); n > most) most = n, best = piece;
    std::vector<uint8_t> solid(m.size(), 1);
    if (!best) return std::vector<uint8_t>(m.size(), 0);
    std::vector<uint8_t> car(m.size());
    for (size_t i = 0; i < m.size(); i++) car[i] = mark[i] == best;
    std::fill(mark.begin(), mark.end(), 0);
    const auto outside = [&](int k) { return !car[k]; };
    for (int x = 0; x < w; x++)
        for (int y : {0, h - 1})
            if (const int i = y * w + x; !mark[i] && !car[i]) flood(i, 1, outside);
    for (int y = 0; y < h; y++)
        for (int x : {0, w - 1})
            if (const int i = y * w + x; !mark[i] && !car[i]) flood(i, 1, outside);
    for (size_t i = 0; i < m.size(); i++) solid[i] = !mark[i];
    return solid;
}

// Where the car is: what differs between the two paint layers, its largest piece with the holes closed.
struct Outline {
    std::vector<uint8_t> changed, kind;  // by pixel; by block: 0 out, 1 edge, 2 inside
    int w = 0, h = 0, bw = 0, bh = 0;
    Box car;
    const char* why = nullptr;
};
// facing, facingEmpty: the layers that say which way a surface faces. Between two pictures the view moves by part of a pixel: every edge of the pattern on the panels
// behind the car differed and left specks round it (2026-12-22). So, with these two layers, a point only counts when it is like none of
// the empty picture's points around it either, specks that don't touch the car go, and inside the car a point of the wall's colour is the wall only when it faces as
// the wall does (a cream boat had holes; along the edge the panels' ribs would count, so there the colour alone decides).
inline bool facesElse(uint32_t a, uint32_t b) {
    constexpr int kTurned = 200;  // of 4095 from one side to the other
    return std::abs(static_cast<int>(a >> 8 & 4095) - static_cast<int>(b >> 8 & 4095)) > kTurned || std::abs(static_cast<int>(a >> 20) - static_cast<int>(b >> 20)) > kTurned;
}
// What stands on the car by something too thin to fill half of a block: a roof lamp on its bracket, a wing's blade on its struts. In one picture its link counted, in
// the next, the car standing just as still, it did not, and the lamp was gone (B-112, 2026-12-28). So the points themselves decide: a piece joins the car when changed
// points lead to it, over a short way. Gives the blocks that such a way runs through.
inline std::vector<uint8_t> joinThin(std::vector<uint8_t>& solid, const std::vector<uint8_t>& most, const std::vector<uint8_t>& changed, int w, int h, int bw, int bh) {
    std::vector<uint8_t> way(solid.size());
    const auto left = [&](size_t b) { return most[b] && !solid[b]; };
    bool any = false;
    for (size_t b = 0; b < solid.size() && !any; b++) any = left(b);
    if (!any) return way;
    const int reach = w / 16;
    const auto blockAt = [&](int x, int y) { return x / kBlock < bw && y / kBlock < bh ? static_cast<int>(static_cast<size_t>(y / kBlock) * bw + x / kBlock) : -1; };
    // How many steps over changed points from the blocks of `from`, 0: further than the reach.
    const auto steps = [&](const std::vector<uint8_t>& from) {
        std::vector<uint16_t> away(changed.size());
        std::vector<int> now, next;
        for (int b = 0; b < bw * bh; b++)
            if (from[b])
                for (int j = 0; j < kBlock; j++)
                    for (int i = 0; i < kBlock; i++)
                        if (const int k = (b / bw * kBlock + j) * w + b % bw * kBlock + i; changed[k]) away[k] = 1, now.push_back(k);
        for (int n = 2; n <= reach && !now.empty(); n++, now.swap(next), next.clear())
            for (const int at : now) {
                const int x = at % w, y = at / w;
                for (int j = (std::max)(y - 1, 0); j <= (std::min)(y + 1, h - 1); j++)
                    for (int i = (std::max)(x - 1, 0); i <= (std::min)(x + 1, w - 1); i++)
                        if (const int k = j * w + i; changed[k] && !away[k]) away[k] = static_cast<uint16_t>(n), next.push_back(k);
            }
        return away;
    };
    const std::vector<uint16_t> car = steps(solid);
    std::vector<uint8_t> joined(solid.size()), seen(solid.size());
    std::vector<int> piece;
    any = false;
    for (int s = 0; s < bw * bh; s++) {
        if (!left(s) || seen[s]) continue;
        piece.assign(1, s), seen[s] = 1;
        bool hangs = false;
        for (size_t n = 0; n < piece.size(); n++) {
            const int x = piece[n] % bw, y = piece[n] / bw;
            for (int j = 0; j < kBlock; j++)
                for (int i = 0; i < kBlock; i++) hangs |= car[static_cast<size_t>(y * kBlock + j) * w + x * kBlock + i] != 0;
            for (int j = (std::max)(y - 1, 0); j <= (std::min)(y + 1, bh - 1); j++)
                for (int i = (std::max)(x - 1, 0); i <= (std::min)(x + 1, bw - 1); i++)
                    if (const int k = j * bw + i; left(k) && !seen[k]) seen[k] = 1, piece.push_back(k);
        }
        if (hangs && piece.size() >= 3)
            for (const int b : piece) joined[b] = 1, any = true;
    }
    if (!any) return way;
    const std::vector<uint16_t> back = steps(joined);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (const size_t i = static_cast<size_t>(y) * w + x; car[i] && back[i] && car[i] + back[i] <= reach)
                if (const int b = blockAt(x, y); b >= 0) way[b] = 1;
    for (size_t b = 0; b < solid.size(); b++) solid[b] |= joined[b];
    return way;
}
inline Outline outline(const Layer& paint, const Layer& paintEmpty, const Layer& facing = {}, const Layer& facingEmpty = {}) {
    Outline o;
    const int w = o.w = paint.width, h = o.h = paint.height;
    if (!paint.data || !paintEmpty.data || paintEmpty.width != w || paintEmpty.height != h) return o.why = "the layers don't fit together", o;
    const bool wall = facing.data && facingEmpty.data;
    const int near_ = w > 1200 ? 2 : 1;
    if (wall && (facing.width != w || facing.height != h || facingEmpty.width != w || facingEmpty.height != h)) return o.why = "the layers don't fit together", o;
    const int bw = o.bw = w / kBlock, bh = o.bh = h / kBlock;
    std::vector<uint8_t> most(static_cast<size_t>(bw) * bh);
    o.changed.resize(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint32_t p = paint.at(x, y);
            bool d = differs(p, paintEmpty.at(x, y));
            if (wall)
                for (int j = (std::max)(y - near_, 0); d && j <= (std::min)(y + near_, h - 1); j++)
                    for (int i = (std::max)(x - near_, 0); d && i <= (std::min)(x + near_, w - 1); i++) d = differs(p, paintEmpty.at(i, j));
            o.changed[static_cast<size_t>(y) * w + x] = d;
        }
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++) {
            int n = 0;
            for (int j = 0; j < kBlock; j++)
                for (int i = 0; i < kBlock; i++) n += o.changed[static_cast<size_t>(y * kBlock + j) * w + x * kBlock + i];
            most[static_cast<size_t>(y) * bw + x] = n * 2 > kBlock * kBlock;
        }
    // Slivers go first (a panel's edge that moved by a hair): only what is at least three blocks wide and high stays.
    const auto around = [&](const std::vector<uint8_t>& m, bool all) {
        std::vector<uint8_t> out(m.size());
        for (int y = 1; y + 1 < bh; y++)
            for (int x = 1; x + 1 < bw; x++) {
                int n = 0;
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++) n += m[static_cast<size_t>(y + j) * bw + x + i];
                out[static_cast<size_t>(y) * bw + x] = all ? n == 9 : n > 0;
            }
        return out;
    };
    std::vector<uint8_t> solid = solidPiece(around(around(most, true), false), bw, bh);
    if (wall) {  // and what is thinner than three blocks but hangs on it: a mast, an aerial, a crane
        std::vector<int> stack;
        for (int i = 0; i < bw * bh; i++)
            if (solid[i]) stack.push_back(i);
        while (!stack.empty()) {
            const int x = stack.back() % bw, y = stack.back() / bw;
            stack.pop_back();
            for (int j = (std::max)(y - 1, 0); j <= (std::min)(y + 1, bh - 1); j++)
                for (int i = (std::max)(x - 1, 0); i <= (std::min)(x + 1, bw - 1); i++)
                    if (const int k = j * bw + i; most[k] && !solid[k]) solid[k] = 1, stack.push_back(k);
        }
    }
    const std::vector<uint8_t> way = wall ? joinThin(solid, most, o.changed, w, h, bw, bh) : std::vector<uint8_t>(solid.size());
    Box b{bw, bh, 0, 0};
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++)
            if (solid[static_cast<size_t>(y) * bw + x]) b = {(std::min)(b.x0, x), (std::min)(b.y0, y), (std::max)(b.x1, x + 1), (std::max)(b.y1, y + 1)};
    // 20 x 8 blocks of a picture 1920 wide; the game's mirror quality on low gives one of some 350, where a sailing boat far enough away for its mast is 15 wide.
    if (b.x1 - b.x0 < std::clamp(bw / 24, 6, 20) || b.y1 - b.y0 < std::clamp(bh / 33, 3, 8)) return o.why = "no car in the picture", o;
    o.car = {b.x0 * kBlock, b.y0 * kBlock, b.x1 * kBlock, b.y1 * kBlock};
    if (b.x0 == 0 || b.y0 == 0 || b.x1 == bw || b.y1 == bh) return o.why = "the car reaches over the edge", o;
    // Well inside the solid part everything counts; along its edge only what changed, which gives the edge its softness.
    const auto isSolid = [&](int x, int y) { return x >= 0 && y >= 0 && x < bw && y < bh && solid[static_cast<size_t>(y) * bw + x]; };
    o.kind.resize(solid.size());
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++) {
            int n = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) n += isSolid(x + i, y + j);
            o.kind[static_cast<size_t>(y) * bw + x] = static_cast<uint8_t>(n == 9 ? 2 : n || way[static_cast<size_t>(y) * bw + x] ? 1 : 0);
        }
    if (wall) {  // along the edge only what hangs together with the inside
        std::vector<uint8_t> holds(o.changed.size());
        std::vector<int> stack;
        const auto kindAt = [&](int x, int y) { return x / kBlock < bw && y / kBlock < bh ? o.kind[static_cast<size_t>(y / kBlock) * bw + x / kBlock] : uint8_t{0}; };
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (const int i = y * w + x; o.changed[i] && kindAt(x, y) == 2) holds[i] = 1, stack.push_back(i);
        while (!stack.empty()) {
            const int at = stack.back(), x = at % w, y = at / w;
            stack.pop_back();
            for (int j = (std::max)(y - 1, 0); j <= (std::min)(y + 1, h - 1); j++)
                for (int i = (std::max)(x - 1, 0); i <= (std::min)(x + 1, w - 1); i++)
                    if (const int k = j * w + i; o.changed[k] && !holds[k] && kindAt(i, j) == 1) holds[k] = 1, stack.push_back(k);
        }
        o.changed.swap(holds);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t& c = o.changed[static_cast<size_t>(y) * w + x];
                if (c || kindAt(x, y) != 2) continue;
                bool turned = true;
                for (int j = (std::max)(y - 1, 0); turned && j <= (std::min)(y + 1, h - 1); j++)
                    for (int i = (std::max)(x - 1, 0); turned && i <= (std::min)(x + 1, w - 1); i++) turned = facesElse(facing.at(x, y), facingEmpty.at(i, j));
                c = turned;
            }
    }
    return o;
}

// Is there a car in the studio, cut off at the picture's edge or not?
inline bool carThere(const Layer& paint, const Layer& paintEmpty, const Layer& facing = {}, const Layer& facingEmpty = {}) {
    const Outline o = facing.data && facingEmpty.data ? outline(paint, paintEmpty, facing, facingEmpty) : outline(paint, paintEmpty);
    return o.car.x1 > o.car.x0;
}

// The still itself, as large as the car fits. colour(x, y, c) gives a pixel's colour for the screen, 0 to 1 before the screen's curve, or says false where one
// looks through the car at the room (between spokes, under a roll bar); at most `most` by `most` of them are mixed into one.
template <class Colour> void fill(Result& r, const Outline& o, int width, int height, int most, const Colour& colour) {
    const float middle[2] = {(r.car.x0 + r.car.x1) / 2.0f, (r.car.y0 + r.car.y1) / 2.0f};
    const float step = (std::max)(static_cast<float>(r.car.x1 - r.car.x0) / width, static_cast<float>(r.car.y1 - r.car.y0) / height) * 1.03f;
    const int n = std::clamp(static_cast<int>(step + .5f), 1, most);
    r.width = width, r.height = height, r.pixels.assign(static_cast<size_t>(width) * height, 0);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            float sum[3] = {};
            int in = 0;
            for (int j = 0; j < n; j++)
                for (int i = 0; i < n; i++) {
                    const int px = static_cast<int>(middle[0] + (x - width * .5f + (i + .5f) / n) * step), py = static_cast<int>(middle[1] + (y - height * .5f + (j + .5f) / n) * step);
                    if (px < 0 || py < 0 || px >= o.bw * kBlock || py >= o.bh * kBlock) continue;
                    const uint8_t k = o.kind[static_cast<size_t>(py / kBlock) * o.bw + px / kBlock];
                    if (!k || (k == 1 && !o.changed[static_cast<size_t>(py) * o.w + px])) continue;
                    float c[3];
                    if (!colour(px, py, c)) continue;
                    for (int q = 0; q < 3; q++) sum[q] += c[q];
                    in++;
                }
            if (!in) continue;
            uint32_t out = static_cast<uint32_t>(in * 255 / (n * n)) << 24;
            for (int q = 0; q < 3; q++) out |= static_cast<uint32_t>(encode(sum[q] / in)) << (8 * q);
            r.pixels[static_cast<size_t>(y) * width + x] = out;
        }
    // The colour of the edge is also under the see-through pixels next to it: the app blends between pixels.
    for (int pass = 0; pass < 2; pass++) {
        const std::vector<uint32_t> was = r.pixels;
        for (int y = 1; y + 1 < height; y++)
            for (int x = 1; x + 1 < width; x++) {
                uint32_t& p = r.pixels[static_cast<size_t>(y) * width + x];
                if (p) continue;
                for (int k : {-1, 1, -width, width})
                    if (const uint32_t q = was[static_cast<size_t>(y) * width + x + k] & 0xFFFFFF) { p = q; break; }
            }
    }
}

// Lit by the game's own lamps: the finished picture, made alike by what the floor before the car gives back against its own colour (the middle value of many places).
inline Result cut(const Layer& finished, const Layer& paint, const Layer& paintEmpty, int width, int height, float brightness) {
    Result r;
    if (!finished.data || finished.width != paint.width || finished.height != paint.height) return r.why = "the layers don't fit together", r;
    const Outline o = outline(paint, paintEmpty);
    r.car = o.car;
    if (o.why) return r.why = o.why, r;
    const int w = o.w, h = o.h;
    float table[256];
    for (int i = 0; i < 256; i++) table[i] = linear(i);
    std::vector<float> seen[3];
    for (int y = r.car.y1; y < (std::min)(r.car.y1 + 400, h); y += 4)
        for (int x = r.car.x0; x < r.car.x1; x += 4) {
            if (o.changed[static_cast<size_t>(y) * w + x]) continue;
            const uint32_t p = paint.at(x, y);
            float f[3];
            decode(finished.at(x, y), f);
            const float c[3] = {table[p & 255], table[p >> 8 & 255], table[p >> 16 & 255]};
            if ((std::min)({c[0], c[1], c[2]}) < .1f || (std::max)({f[0], f[1], f[2]}) <= 0) continue;
            for (int k = 0; k < 3; k++) seen[k].push_back(f[k] / c[k]);
        }
    if (seen[0].size() < 200) return r.why = "too little floor to see the light on", r;
    for (int k = 0; k < 3; k++) {
        std::nth_element(seen[k].begin(), seen[k].begin() + seen[k].size() / 2, seen[k].end());
        r.light[k] = seen[k][seen[k].size() / 2];
        if (r.light[k] <= 0) return r.why = "no light", r;
    }
    fill(r, o, width, height, 64, [&](int x, int y, float* c) {
        decode(finished.at(x, y), c);
        for (int q = 0; q < 3; q++) {  // bright places bend over before they are mixed, so that a glint doesn't leave a hard edge
            const float v = c[q] / r.light[q] * brightness;
            c[q] = v * (1 + v / 9) / (1 + v);
        }
        return true;
    });
    return r;
}

// ---- A light of our own. The game's lamps can't be relied on (dark or uneven for reasons not found, and as bright as the player's own view happens to be), so the
// car is lit here, from what the game drew before any light: the same studio every time, by day and by night, wherever the player is. ----
// The layers, all 4 bytes a pixel (seen 2026-12-17, build 1.0.2.1):
//   paint    red green blue = the colour itself, for the screen; the fourth byte = glass (0 none, 128 and more all of it)
//   surface  bits 8..19 and 20..31 = which way the surface faces, in the world, folded onto a square (x, y; z = 1 - |x| - |y|, below 0 = facing down)
//   mirror   red green blue = how much it mirrors, looked at straight on, for the screen (36 = paint, rubber, cloth; higher and coloured = metal)
//   kind     blue = how smooth, 0 matt (13 a tyre) to 255 (209 car paint)
//   coat     anything but 0 = the car's own paint, with its clear coat
struct Layers {
    Layer paint, surface, mirror, kind, coat;
    float angle = 36;  // of the camera, top to bottom, degrees
};
struct Studio {
    float right[3], up[3], ahead[3], tanX, tanY, table[256];
    Studio(const Layers& l) {
        // The camera: 6.7 m from the middle at the corner between +x and +y, 1.4 m higher than what it looks at.
        const float e[3] = {4.7376f, 4.7376f, 1.4f}, d = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        for (int k = 0; k < 3; k++) ahead[k] = -e[k] / d;
        const float r = std::hypot(ahead[0], ahead[1]);
        right[0] = ahead[1] / r, right[1] = -ahead[0] / r, right[2] = 0;
        up[0] = right[1] * ahead[2] - right[2] * ahead[1], up[1] = right[2] * ahead[0] - right[0] * ahead[2], up[2] = right[0] * ahead[1] - right[1] * ahead[0];
        tanY = std::tan(l.angle * 3.14159265f / 360), tanX = tanY * l.paint.width / l.paint.height;
        for (int i = 0; i < 256; i++) table[i] = linear(i);
    }
};
inline float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
// Darker than a real studio, and flat edges mirror less than they would (2026-12-22, the user: a glare that spoils the colours): a red roof came out pink, white hulls
// grey, black cars charcoal. What the game gives as the paint's colour has to be what one sees.
// What a mirror sees in direction d: a long soft box overhead, a strip of light on either side, a pale wall, a grey floor. blur: 0 a perfect mirror, 1 matt.
inline float room(const float* d, float blur) {
    if (d[2] < 0) return 0.06f + 0.10f * smooth(-.6f, 0, d[2]);
    const float flat = std::hypot(d[0], d[1]) + 1e-6f;
    const auto strip = [&](float height, float wide, float cosA, float sinA, float strength) {
        const float h = (d[2] - height) / (wide + .5f * blur), toward = .5f + .5f * (d[0] * cosA + d[1] * sinA) / flat;
        return std::exp(-h * h) * toward * toward * strength;
    };
    return 0.20f + 0.10f * d[2] + smooth(.55f - .5f * blur, .80f + .2f * blur, d[2]) * 1.3f + strip(.28f, .10f, .70711f, .70711f, 1.5f) + strip(.22f, .08f, -.98769f, -.15643f, 0.7f);
}
// Four narrow tubes over the car, along it. Only the clear coat mirrors them: bright lines that show the shape of glossy paint, black and dark red above all,
// and leave its colour alone (chosen by the user from pictures, 2026-12-28; a stronger light everywhere had spoiled the colours).
// p: the point, d: where a mirror there looks; both from the middle of the car, in metres for one that fits the usual studio, larger ones shrunk to that.
inline float tubes(const float* p, const float* d) {
    constexpr float at[4][3] = {{2.7f, 1.15f, .055f}, {1.25f, 2.6f, .07f}, {-.35f, 2.9f, .07f}, {-2.6f, 2.2f, .07f}};  // x, z, how thick
    float sum = 0;
    const float flat = d[0] * d[0] + d[2] * d[2] + 1e-6f;
    for (const auto& a : at) {
        const float x = a[0] - p[0], z = a[1] - p[2], t = (x * d[0] + z * d[2]) / flat;
        if (t <= 0) continue;
        const float dx = x - t * d[0], dz = z - t * d[2], along = p[1] + t * d[1];
        sum += std::exp(-(dx * dx + dz * dz) / (a[2] * a[2])) * (1 - smooth(2.6f, 3.4f, std::abs(along)));
    }
    return sum;
}
constexpr float kTubes = 15;  // how strong
// One pixel's colour for the screen, 0 to 1 before the screen's curve.
// through: the room is seen here through the car's glass, front and back: dark glass instead.
inline void shade(const Layers& l, const Studio& s, int x, int y, bool through, float* out) {
    const uint32_t p = l.paint.at(x, y), v = l.surface.at(x, y), m = l.mirror.at(x, y);
    float n[3] = {(v >> 8 & 4095) / 4095.0f * 2 - 1, (v >> 20) / 4095.0f * 2 - 1, 0};
    n[2] = 1 - std::abs(n[0]) - std::abs(n[1]);
    if (const float t = -n[2]; t > 0) n[0] += n[0] >= 0 ? -t : t, n[1] += n[1] >= 0 ? -t : t;
    const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-9f;
    const float sx = (x + .5f) / l.paint.width * 2 - 1, sy = 1 - (y + .5f) / l.paint.height * 2;
    float eye[3], el = 0;  // from the surface to the camera
    for (int k = 0; k < 3; k++) n[k] /= nl, eye[k] = -(s.ahead[k] + sx * s.tanX * s.right[k] + sy * s.tanY * s.up[k]), el += eye[k] * eye[k];
    el = std::sqrt(el);
    float ne = 0;
    for (int k = 0; k < 3; k++) eye[k] /= el, ne += n[k] * eye[k];
    ne = std::clamp(ne, 0.0f, 1.0f);
    float seen[3];  // where a mirror here looks
    for (int k = 0; k < 3; k++) seen[k] = 2 * ne * n[k] - eye[k];
    float place[3];  // where the point is, as if as far from the camera as the car's middle: near enough, there is no layer that tells
    for (int k = 0; k < 3; k++) place[k] = (-s.ahead[k] - eye[k] * el) * 6.845f;
    // Light on matt surfaces: more from above than from the floor, a key light from the camera's left and above, a weak one from the right.
    constexpr float key[3] = {0.14938f, 0.74690f, 0.64732f}, fill[3] = {0.80822f, -0.30308f, 0.50514f};
    float half[3], hl = 0, nk = 0, nf = 0, nh = 0;
    for (int k = 0; k < 3; k++) half[k] = key[k] + eye[k], hl += half[k] * half[k], nk += n[k] * key[k], nf += n[k] * fill[k];
    hl = std::sqrt(hl) + 1e-9f;
    for (int k = 0; k < 3; k++) nh += n[k] * half[k] / hl;
    nk = (std::max)(nk, 0.0f), nf = (std::max)(nf, 0.0f), nh = std::clamp(nh, 0.0f, 1.0f);
    const float above = n[2] * .5f + .5f, light = (0.18f + 0.82f * above * std::sqrt(above)) * 0.62f + nk * 1.45f + nf * 0.30f;
    const float smoothness = (l.kind.at(x, y) >> 16 & 255) / 255.0f, glass = (std::min)((p >> 24) / 128.0f, 1.0f), coat = l.coat.at(x, y) ? 1.0f : 0.0f;
    const float edge = (1 - ne) * (1 - ne) * (1 - ne) * (1 - ne) * (1 - ne);  // mirrors more when looked at flatly
    const float matt = room(seen, (1 - smoothness) * .9f) * (0.25f + 0.75f * smoothness * smoothness), sharp = room(seen, .02f);
    const float power = 20 + 900 * smoothness * smoothness * smoothness, glint = std::pow(nh, power) * (power + 2) / 8 * nk * 0.9f, coatGlint = std::pow(nh, 1500.0f) * 40 * nk;
    const float lines = coat > 0 ? tubes(place, seen) * kTubes : 0;
    const float coatMirrors = (0.04f + 0.20f * edge) * coat, glassMirrors = 0.08f + 0.92f * edge;
    for (int k = 0; k < 3; k++) {
        const float colour = through ? 0.012f : s.table[p >> (8 * k) & 255], straight = (std::min)(s.table[m >> (8 * k) & 255] * 2.2f, 1.0f), mirrors = straight + (1 - straight) * edge * 0.25f;
        float body = colour * light * (1 - mirrors * .5f) + (matt + glint) * mirrors;
        body = body * (1 - coatMirrors * .6f) + (sharp + coatGlint + lines) * coatMirrors;
        const float window = colour * light * 0.30f * (1 - glassMirrors) + sharp * glassMirrors;
        float c = (body * (1 - glass) + window * glass) * 0.84f;
        c = (std::min)(c / (1 + c * 0.28f), 1.0f);            // bright places bend over
        out[k] = c * c * (3 - 2 * c) * 0.45f + c * 0.55f;  // and a little more contrast
    }
}
inline Result cut(const Layers& l, const Layer& paintEmpty, const Layer& facingEmpty, int width, int height) {
    Result r;
    for (const Layer* o : {&l.surface, &l.mirror, &l.kind, &l.coat})
        if (!o->data || o->width != l.paint.width || o->height != l.paint.height) return r.why = "the layers don't fit together", r;
    const Outline o = facingEmpty.data ? outline(l.paint, paintEmpty, l.surface, facingEmpty) : outline(l.paint, paintEmpty);
    r.car = o.car;
    if (o.why) return r.why = o.why, r;
    const Studio s(l);
    fill(r, o, width, height, 4, [&](int x, int y, float* c) {
        const bool room = !o.changed[static_cast<size_t>(y) * o.w + x];  // the same paint as without the car: the room itself
        if (room && !(l.paint.at(x, y) >> 24)) return false;
        return shade(l, s, x, y, room, c), true;
    });
    return r;
}
}  // namespace still
