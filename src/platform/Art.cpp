// =============================================================================
//  platform/Art.cpp — every texture and character, built by code.
//
//  Find animalShapes or drawUmbra: a character is a list of balls, rods and cones
//  around the point (0, 0, 0), which is then moved, turned and stretched into place.
//  Change one number and look: this is the friendliest file to play with.
// =============================================================================
#include "platform/Art.hpp"

#include "core/MathUtil.hpp"
#include "core/Rng.hpp"
#include "platform/Gfx.hpp"
#include "platform/Solid.hpp"
#include "platform/Ui.hpp"

#include <rlgl.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace lumbra {

using namespace gfx;

namespace {

// ---- Value noise: smooth pseudo-random hills, the basis of "natural" texture.
float valueNoise(float x, float y, int seed) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(xi);
    const float fy = y - static_cast<float>(yi);
    const float u = fx * fx * (3 - 2 * fx);
    const float v = fy * fy * (3 - 2 * fy);
    const float a = hash01(xi, yi, seed);
    const float b = hash01(xi + 1, yi, seed);
    const float c = hash01(xi, yi + 1, seed);
    const float d = hash01(xi + 1, yi + 1, seed);
    return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}
/// Fractal (layered) noise: big shapes + smaller detail.
float fbm(float x, float y, int seed, int octaves = 4) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * valueNoise(x * freq, y * freq, seed + o * 17);
        amp *= 0.5f;
        freq *= 2.0f;
    }
    return sum;
}
/// Same, but tileable horizontally with period `px` (for scrolling layers).
float fbmTileX(float x, float y, float period, int seed) {
    const float t = x / period;
    return lerpf(fbm(x, y, seed), fbm(x - period, y, seed), t);
}

/// An image we write directly, pixel by pixel.
struct Canvas {
    int w, h;
    std::vector<Color> px;
    Canvas(int width, int height, Color fill = BLANK)
        : w(width), h(height), px(static_cast<std::size_t>(width * height), fill) {}
    Color& at(int x, int y) { return px[static_cast<std::size_t>(y * w + x)]; }
    void blend(int x, int y, Color c) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        Color& d = at(x, y);
        const float a = c.a / 255.0f;
        d.r = static_cast<unsigned char>(d.r + (c.r - d.r) * a);
        d.g = static_cast<unsigned char>(d.g + (c.g - d.g) * a);
        d.b = static_cast<unsigned char>(d.b + (c.b - d.b) * a);
        d.a = static_cast<unsigned char>(std::min(255.0f, d.a + c.a * (1.0f - d.a / 255.0f)));
    }
    void disc(float cx, float cy, float r, Color c) {
        for (int y = static_cast<int>(cy - r - 1); y <= static_cast<int>(cy + r + 1); ++y)
            for (int x = static_cast<int>(cx - r - 1); x <= static_cast<int>(cx + r + 1); ++x) {
                const float d = std::sqrt((x + 0.5f - cx) * (x + 0.5f - cx) +
                                          (y + 0.5f - cy) * (y + 0.5f - cy));
                const float cover = clampv(r - d + 0.5f, 0.0f, 1.0f); // soft (anti-aliased) edge
                if (cover > 0) blend(x, y, fade(c, cover));
            }
    }
    rl::Texture upload(bool repeat, bool mipmaps = false) const {
        Image img{};
        img.width = w;
        img.height = h;
        img.mipmaps = 1;
        img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        img.data = const_cast<Color*>(px.data()); // LoadTextureFromImage copies to the GPU
        rl::Texture t(LoadTextureFromImage(img));
        // OpenGL ES 2 (Android) only allows mipmaps and REPEAT on power-of-two
        // textures; anything else would render black on the phone.
        const bool pot = (w & (w - 1)) == 0 && (h & (h - 1)) == 0;
        if (mipmaps && pot) GenTextureMipmaps(&t.get());
        SetTextureFilter(t.get(),
                         t.get().mipmaps > 1 ? TEXTURE_FILTER_TRILINEAR : TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t.get(), repeat && pot ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
        return t;
    }
};

/// A root that hangs and wanders downwards, drawn as a chain of shrinking discs.
void drawRootInto(Canvas& c, float x, float y, float length, float thick, Color col, Rng& rng) {
    float angle = kPi * 0.5f + rng.range(-0.3f, 0.3f);
    for (float d = 0; d < length; d += 1.5f) {
        const float t = d / length;
        c.disc(x, y, thick * (1.0f - t * 0.85f), col);
        angle += rng.range(-0.08f, 0.08f);
        angle = clampv(angle, kPi * 0.25f, kPi * 0.75f);
        x += std::cos(angle) * 1.5f;
        y += std::sin(angle) * 1.5f;
        if (rng.chance(0.012f) && t < 0.7f) // a little side rootlet
            drawRootInto(c, x, y, length * (1 - t) * 0.45f, thick * 0.5f, col, rng);
    }
}

} // namespace

Friend friendFromName(const char* name) {
    if (std::strcmp(name, "Mukisa") == 0) return Friend::Mukisa;
    if (std::strcmp(name, "Okello") == 0) return Friend::Okello;
    if (std::strcmp(name, "Jjajja") == 0) return Friend::Jjajja;
    if (std::strcmp(name, "Opio") == 0) return Friend::Opio;
    if (std::strcmp(name, "Akello") == 0) return Friend::Akello;
    if (std::strcmp(name, "Apio") == 0) return Friend::Apio;
    if (std::strcmp(name, "Wanjala") == 0) return Friend::Wanjala;
    return Friend::Nakato;
}

const Texture2D& Art::kitenge(int pattern, int palette) const {
    return kitenge_[static_cast<std::size_t>((pattern % 3) * 5 + (palette % 5))].get();
}

void Art::build() {
    // ---- 1. Kitenge / barkcloth patterns (3 motifs x 5 colourways), tileable 64x64.
    for (int pattern = 0; pattern < 3; ++pattern)
        for (int palette = 0; palette < 5; ++palette) {
            const auto& p = pal::kKitenge[palette];
            Canvas c(64, 64, p[0]);
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) {
                    const float fx = static_cast<float>(x) + 0.5f;
                    const float fy = static_cast<float>(y) + 0.5f;
                    Color col = p[0];
                    if (pattern == 0) { // zig-zag chevrons
                        const float tri =
                            std::fabs(std::fmod(fx, 16.0f) - 8.0f); // 0..8 triangle wave
                        const float band = std::fmod(fy + tri * 1.2f, 16.0f);
                        if (band < 5)
                            col = p[1];
                        else if (band < 7)
                            col = p[2];
                        else if (band > 12 && band < 13.5f)
                            col = p[3];
                    } else if (pattern == 1) { // diamonds
                        const float cx = std::fmod(fx, 32.0f) - 16.0f;
                        const float cy = std::fmod(fy, 32.0f) - 16.0f;
                        const float d = std::fabs(cx) + std::fabs(cy);
                        if (d < 4)
                            col = p[3];
                        else if (d < 9)
                            col = p[2];
                        else if (d < 14)
                            col = p[1];
                        else if (d > 15.0f && d < 16.5f)
                            col = p[3];
                    } else { // concentric circles (like a woven basket lid)
                        const float cx = std::fmod(fx, 32.0f) - 16.0f;
                        const float cy = std::fmod(fy, 32.0f) - 16.0f;
                        const float d = std::sqrt(cx * cx + cy * cy);
                        if (d < 3)
                            col = p[3];
                        else if (d < 15) {
                            const int ring = static_cast<int>(d / 3.0f);
                            col = (ring % 2) ? p[1] : p[2];
                        }
                    }
                    // A little cloth grain so it does not look like flat vector art.
                    const float grain = 0.9f + 0.1f * hash01(x, y, pattern * 31 + palette);
                    c.at(x, y) = {static_cast<unsigned char>(col.r * grain),
                                  static_cast<unsigned char>(col.g * grain),
                                  static_cast<unsigned char>(col.b * grain), 255};
                }
            kitenge_[static_cast<std::size_t>(pattern * 5 + palette)] = c.upload(true);
        }

    // ---- 2. Soft radial light (white centre fading to transparent).
    {
        Canvas c(128, 128);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                const float dx = (static_cast<float>(x) + 0.5f - 64.0f) / 64.0f;
                const float dy = (static_cast<float>(y) + 0.5f - 64.0f) / 64.0f;
                const float d = clampv(std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                const float a = (1.0f - d) * (1.0f - d);
                c.at(x, y) = {255, 255, 255, static_cast<unsigned char>(a * 255)};
            }
        light_ = c.upload(false);
    }

    // ---- 3. Vignette: darkens the corners to focus the eye on the middle.
    {
        Canvas c(320, 180);
        for (int y = 0; y < 180; ++y)
            for (int x = 0; x < 320; ++x) {
                const float dx = (static_cast<float>(x) / 319.0f - 0.5f) * 2.0f;
                const float dy = (static_cast<float>(y) / 179.0f - 0.5f) * 2.0f;
                const float d = std::sqrt(dx * dx * 0.8f + dy * dy * 1.1f);
                const float a = smoothstep(0.6f, 1.45f, d) * 0.62f;
                c.at(x, y) = {pal::kNight.r, pal::kNight.g, pal::kNight.b,
                              static_cast<unsigned char>(a * 255)};
            }
        vignette_ = c.upload(false);
    }

    // ---- 4. Far burrow wall: layered murram strata, pebbles and warm glowing
    //         tunnel openings in the distance. Tileable horizontally (1024 px).
    {
        constexpr int W = 1024;
        constexpr int H = 720;
        Canvas c(W, H);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float n = fbmTileX(fx / 110.0f, fy / 110.0f, W / 110.0f, 3);
                const float strata = 0.5f + 0.5f * std::sin(fy / 26.0f + n * 5.0f);
                const float depth = fy / H; // deeper = darker
                Color base = mix(rgb(0x4A2016), rgb(0x24100B), depth * 0.9f);
                base = mix(base, rgb(0x5A2A1C), strata * 0.35f);
                const float grain = 0.88f + 0.12f * hash01(x, y, 5);
                c.at(x, y) = {static_cast<unsigned char>(base.r * grain),
                              static_cast<unsigned char>(base.g * grain),
                              static_cast<unsigned char>(base.b * grain), 255};
            }
        Rng rng(77);
        for (int i = 0; i < 260; ++i) { // pebbles and laterite nodules
            const float x = rng.range(0, W);
            const float y = rng.range(0, H);
            const float r = rng.range(1.5f, 5.0f);
            const Color pc = rng.chance(0.5f) ? rgb(0x6A3A26) : rgb(0x2A120B);
            c.disc(x, y, r, fade(pc, 0.5f));
            if (x < 8) c.disc(x + W, y, r, fade(pc, 0.5f));
            if (x > W - 8) c.disc(x - W, y, r, fade(pc, 0.5f));
        }
        for (int i = 0; i < 2; ++i) { // two distant tunnel openings, faintly lit by dawn
            const float x = 260.0f + static_cast<float>(i) * 512.0f + rng.range(-40, 40);
            const float y = rng.range(200, 420);
            const float r = rng.range(22, 34);
            for (float g = r * 2.2f; g > r; g -= 2.0f)
                c.disc(x, y, g, fade(pal::kDawn, 0.010f));
            c.disc(x, y, r, rgb(0x1C0C09));
            c.disc(x - r * 0.15f, y - r * 0.1f, r * 0.7f, fade(pal::kDawn, 0.10f));
        }
        farWall_ = c.upload(true, true);
    }

    // ---- 5. Middle layer: hanging roots (transparent background), tileable 1280 px.
    {
        constexpr int W = 1280;
        constexpr int H = 720;
        Canvas c(W, H);
        Rng rng(1234);
        for (int i = 0; i < 26; ++i) {
            const float x = rng.range(20, W - 20);
            drawRootInto(c, x, -4, rng.range(80, 300), rng.range(3, 7), fade(rgb(0x2E140C), 0.75f),
                         rng);
        }
        for (int i = 0; i < 10; ++i) { // roots reaching up from below
            Rng r2(900 + static_cast<std::uint32_t>(i));
            const float x = rng.range(20, W - 20);
            float y = H + 4.0f;
            float px = x;
            const float len = rng.range(60, 160);
            for (float d = 0; d < len; d += 1.5f) {
                c.disc(px, y, 4.0f * (1 - d / len), fade(rgb(0x2E140C), 0.6f));
                y -= 1.5f;
                px += r2.range(-1.0f, 1.0f);
            }
        }
        midLayer_ = c.upload(true, true);
    }

    // ---- 6. Soil detail: grain + clumps, multiplied over the murram tiles.
    {
        Canvas c(256, 256);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                const float n =
                    fbm(static_cast<float>(x) / 32.0f, static_cast<float>(y) / 32.0f, 9);
                const float tile = lerpf(
                    n, fbm((static_cast<float>(x) - 256) / 32.0f, static_cast<float>(y) / 32.0f, 9),
                    static_cast<float>(x) / 256.0f);
                const float g = 0.78f + 0.3f * tile + 0.08f * hash01(x, y, 3);
                const auto v = static_cast<unsigned char>(clampv(g, 0.0f, 1.0f) * 255);
                c.at(x, y) = {v, v, v, 255};
            }
        soilNoise_ = c.upload(true);
    }
}

// =============================================================================
//  Characters: 3D models built from balls, cones and rods
//
//  Each animal looks to the right (+x), stands on y = 0, and has its left side
//  towards you (+z). The still parts are baked once; only what moves (feet, eyes,
//  the brush) is placed afresh each time.
// =============================================================================
namespace {

using solid::ball;
using solid::box;
using solid::cone;
using solid::rod;

/// Everything about an animal that does not move.
void animalShapes(Species species, Color skin, Color shade) {
    const Color dark = mix(shade, pal::kKatoLine, 0.55f);
    const Color belly = mix(skin, WHITE, 0.35f);
    ball({-2, -20, 0}, {24, 17, 17}, skin);
    ball({1, -14, 0}, {19, 11, 14}, belly);
    ball({17, -29, 0}, {14, 13.5f, 13.5f}, skin);
    ball({27, -25, 0}, {9, 6.5f, 6.8f}, mix(skin, WHITE, 0.18f));
    ball({35, -26.5f, 0}, {3.0f, 2.6f, 3.0f}, rgb(0xB5485E));
    for (const float z : {-1.0f, 1.0f}) {
        ball({21, -24, z * 11}, {4, 2.6f, 2.2f}, mix(skin, pal::kDawnPink, 0.6f)); // blush
        if (species != Species::Hare && species != Species::Bushbaby)
            ball({10, -38, z * 9}, {4.2f, 4.8f, 2.6f}, dark);
    }
    switch (species) {
    case Species::Pangolin: {
        // Overlapping scales in rows over the back, each leaning a little backwards.
        for (int i = 0; i < 7; ++i) {
            const float x = 15.0f - static_cast<float>(i) * 6.6f;
            const float around = std::sqrt(std::max(0.05f, 1.0f - (x + 2) * (x + 2) / 720.0f));
            for (int k = -3; k <= 3; ++k) {
                const float a = (static_cast<float>(k) + (i % 2 ? 0.5f : 0.0f)) * 0.47f;
                if (std::fabs(a) > 1.5f) continue;
                ball({x - 2, -20 - std::cos(a) * 17.5f * around, std::sin(a) * 18.5f * around},
                     {6.6f, 4.2f, 5.6f}, (i + k + 8) % 2 ? shade : mix(shade, skin, 0.4f));
            }
        }
        for (int i = 0; i < 3; ++i)
            for (int k = -1; k <= 1; ++k)
                ball({21.0f - static_cast<float>(i) * 6.0f,
                      -41.0f + std::fabs(static_cast<float>(k)) * 3.0f +
                          static_cast<float>(i == 1 ? -1 : 0),
                      static_cast<float>(k) * 7.0f},
                     {5.2f, 3.4f, 4.6f}, (i + k) % 2 ? shade : mix(shade, skin, 0.4f));
        for (int i = 0; i <= 9; ++i) { // the long, heavy, scaly tail
            const float t = static_cast<float>(i) / 9.0f;
            const float r = lerpf(11.5f, 2.6f, t);
            ball({-20 - 34 * t, -14 + 9 * t, 0}, {r * 0.85f, r * 0.75f, r},
                 i % 2 ? shade : mix(shade, dark, 0.4f));
        }
        break;
    }
    case Species::Hare:
        for (const float z : {-1.0f, 1.0f}) {
            rod({12, -39, z * 5}, {5, -66, z * 8}, 4.2f, skin);
            ball({5, -66, z * 8}, {4.2f, 5.5f, 4.2f}, skin);
            rod({14.5f, -42, z * 5.5f}, {8, -64, z * 8.5f}, 2.2f, pal::kDawnPink);
        }
        ball({-26, -20, 0}, {7, 7, 7}, mix(skin, WHITE, 0.7f));
        break;
    case Species::Hedgehog:
        for (int i = 0; i < 8; ++i)
            for (int k = -4; k <= 4; ++k) {
                const float u = -0.95f + 0.24f * static_cast<float>(i) + (k % 2 ? 0.1f : 0.0f);
                const float a = static_cast<float>(k) * 0.36f;
                const float r = std::sqrt(std::max(0.08f, 1.0f - u * u));
                const Vec3 out{u, -std::cos(a) * r, std::sin(a) * r};
                const Vec3 at{-2 + out.x * 22, -20 + out.y * 15, out.z * 15};
                cone(at, at + Vec3{out.x * 15 - 5, out.y * 15, out.z * 14}, 3.0f,
                     k % 2 ? shade : mix(shade, rgb(0xF0DFB8), 0.55f));
            }
        break;
    case Species::Bushbaby:
        for (const float z : {-1.0f, 1.0f}) {
            ball({13, -42, z * 13}, {4, 9, 8.5f}, shade);
            ball({15, -42, z * 13.5f}, {3, 6, 5.6f}, mix(pal::kDawnPink, skin, 0.35f));
        }
        for (int i = 0; i <= 7; ++i) {
            const float t = static_cast<float>(i) / 7.0f;
            ball({-22 - 22 * t, -14 - 22 * t * t, 0}, {6, 6, 6}, mix(shade, skin, 0.2f));
        }
        break;
    case Species::Tortoise: {
        const Color shell = rgb(0x6E6D38);
        ball({-5, -24, 0}, {29, 21, 25}, shell);
        ball({-5, -13, 0}, {31, 4.5f, 27}, rgb(0xC9B66A));
        for (int i = -1; i <= 1; ++i)
            for (int k = -1; k <= 1; ++k) {
                const float a = static_cast<float>(k) * 0.72f;
                const float x = static_cast<float>(i) * 14.0f;
                const float r = std::sqrt(1.0f - x * x / 900.0f);
                ball({-5 + x, -24 - std::cos(a) * 19.5f * r, std::sin(a) * 23.5f * r},
                     {7.0f, 4.0f, 7.0f}, (i + k) % 2 ? rgb(0xA9A45A) : rgb(0x8E8C49));
            }
        break;
    }
    case Species::CaneRat:
        rod({-24, -12, 0}, {-42, -5, 0}, 1.8f, shade);
        break;
    }
}

/// Put down the animal's own little world: where it stands, which way it looks.
/// RAII: everything drawn until the end of the block belongs to the animal.
class Standing {
public:
    Standing(Vec2 foot, const CritterPose& pose) {
        solid::nextModel();
        rlPushMatrix();
        rlTranslatef(foot.x, foot.y, 0);
        // Turned a little towards you, so that the face can be seen.
        rlRotatef(-26.0f * pose.facing, 0, 1, 0);
        rlRotatef(pose.lean * RAD2DEG, 0, 0, 1);
        const float deep = (std::fabs(pose.squashX) + pose.squashY) * 0.5f;
        rlScalef(pose.facing * pose.squashX, pose.squashY, deep);
    }
    ~Standing() { rlPopMatrix(); }
    Standing(const Standing&) = delete;
    Standing& operator=(const Standing&) = delete;
};

float bobOf(const CritterPose& pose, float time) {
    return pose.airborne ? 0.0f
                         : -std::fabs(std::sin(pose.runPhase)) * 3.0f * pose.runAmount +
                               std::sin(time * 2.4f) * 0.5f * (1.0f - pose.runAmount);
}

/// The parts that move. Call while a Standing is alive.
void movingParts(const CritterPose& pose, Color skin, Color shade, float time, Species species) {
    const float run = pose.runAmount;
    const float bob = bobOf(pose, time);
    const Color paw = mix(skin, shade, 0.55f);
    for (int i = 0; i < 4; ++i) { // four feet, opposite pairs together
        const float phase = pose.runPhase + ((i == 0 || i == 3) ? 0.0f : kPi);
        const float step = std::sin(phase) * 7.5f * run;
        const float up =
            std::max(0.0f, std::cos(phase)) * 5.0f * run + (pose.airborne ? 3.0f : 0.0f);
        ball({(i < 2 ? 11.0f : -13.0f) + step, -3.6f - up, i % 2 ? 9.0f : -9.0f},
             {7.2f, 4.2f, 5.2f}, paw);
    }
    const bool big = species == Species::Bushbaby;
    const Expression ex = pose.expression;
    for (const float z : {-1.0f, 1.0f}) { // eyes and brows
        const Vec3 eye{26.0f, -33.0f + bob, z * 8.2f};
        if (big) ball({25.2f, eye.y, z * 8.0f}, {4.8f, 6.2f, 5.0f}, rgb(0xE8A23A));
        const float open = ex == Expression::Surprised ? 1.35f : 1.0f;
        if (pose.blink > 0.5f || ex == Expression::Happy) { // shut, or smiling
            rod({eye.x + 1, eye.y + 0.8f, eye.z - 2.6f}, {eye.x + 1.6f, eye.y - 1.2f, eye.z}, 0.9f,
                pal::kNight);
            rod({eye.x + 1.6f, eye.y - 1.2f, eye.z}, {eye.x + 1, eye.y + 0.8f, eye.z + 2.6f}, 0.9f,
                pal::kNight);
        } else {
            ball(eye, {2.6f, 3.5f * open, 3.0f * open}, pal::kNight);
            ball({eye.x + 2.0f, eye.y - 1.3f, eye.z + 0.9f}, {0.9f, 1.1f, 1.0f}, WHITE, 1.0f);
        }
        if (ex == Expression::Sad || ex == Expression::Determined || ex == Expression::Surprised) {
            const float in =
                ex == Expression::Sad ? -3.0f : (ex == Expression::Determined ? 2.2f : -1.5f);
            const float out =
                ex == Expression::Sad ? 1.4f : (ex == Expression::Determined ? -2.0f : -1.5f);
            rod({eye.x + 1.5f, eye.y - 6 + in, z * 4.5f},
                {eye.x - 0.5f, eye.y - 6 + out, z * 11.5f}, 1.1f, mix(shade, pal::kKatoLine, 0.7f));
        }
    }
    if (ex == Expression::Surprised)
        ball({33, -20.5f + bob, 0}, {1.6f, 2.4f, 2.2f}, rgb(0x5A2026));
    else
        for (const float z : {-1.0f, 1.0f}) { // a smile goes up at the ends, a frown down
            const float end =
                ex == Expression::Sad ? 1.8f : (ex == Expression::Happy ? -2.2f : -0.5f);
            rod({33.5f, -21 + bob, 0}, {30.5f, -21 + end + bob, z * 4.2f}, 0.8f, rgb(0x5A2026));
        }
    // The near arm: holds the brush, or reaches out for a hug.
    const Vec3 shoulder{9, -18 + bob, 13};
    const Vec3 hand{21 + pose.hug * 9, -11 - pose.hug * 15 + bob + std::sin(time * 3) * 0.7f, 15};
    if (pose.hug > 0.02f || pose.brush.a > 0) {
        rod(shoulder, hand, 3.3f, mix(skin, shade, 0.3f));
        ball(hand, {4, 4, 4}, paw);
        if (pose.hug > 0.02f) {
            rod({9, -18 + bob, -13}, {hand.x, hand.y, -15}, 3.3f, mix(skin, shade, 0.3f));
            ball({hand.x, hand.y, -15}, {4, 4, 4}, paw);
        }
    }
    if (pose.brush.a > 0 && pose.hug < 0.5f) {
        const Vec3 tip{hand.x + 13, hand.y - 24, 18};
        rod({hand.x - 3, hand.y + 5, 15}, tip, 1.7f, rgb(0x8A5A2B));
        ball(tip, {4.6f, 6.2f, 4.6f}, pose.brush, 0.35f);
    }
}

std::string colorName(Color a, Color b) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02x%02x%02x-%02x%02x%02x", a.r, a.g, a.b, b.r, b.g, b.b);
    return buf;
}

} // namespace

void Art::drawCritter(Vec2 foot, const CritterPose& pose, Color skin, Color shade, float time,
                      Species species) {
    const std::string name =
        "animal" + std::to_string(static_cast<int>(species)) + colorName(skin, shade);
    const Standing here(foot, pose);
    rlPushMatrix();
    rlTranslatef(0, bobOf(pose, time), 0);
    solid::draw(solid::cached(name, [&] { animalShapes(species, skin, shade); }));
    rlPopMatrix();
    movingParts(pose, skin, shade, time, species);
}

void Art::drawKato(Vec2 foot, const CritterPose& pose, float time) {
    drawCritter(foot, pose, pal::kKatoSkin, pal::kKatoShade, time, Species::Pangolin);
    // A kitenge scarf, and dabs of dried paint on the scales of a keen painter.
    const Standing here(foot, pose);
    const auto& k = pal::kKitenge[0];
    rlPushMatrix();
    rlTranslatef(0, bobOf(pose, time), 0);
    solid::draw(solid::cached("kato scarf", [&] {
        for (int i = 0; i < 16; ++i) {
            const float a = static_cast<float>(i) / 16.0f * kTau;
            ball({8.0f - 2.0f * std::cos(a), -25.0f - std::cos(a) * 11.5f, std::sin(a) * 14.0f},
                 {4.6f, 4.2f, 4.2f}, i % 2 ? k[0] : k[1]);
        }
        ball({-6, -38, 7}, {3.6f, 2.2f, 3.2f}, pal::kTeal);
        ball({-15, -33, 12}, {3.2f, 2.2f, 3.0f}, pal::kFfene);
        ball({-10, -36, -8}, {3.2f, 2.2f, 3.0f}, pal::kDawnPink);
    }));
    const float flutter =
        std::sin(time * 9.0f) * (1.5f + 4.0f * pose.runAmount) + (pose.airborne ? -8.0f : 0.0f);
    rod({3, -22, 14}, {-9, -18 + flutter * 0.6f, 20}, 3.2f, k[2]);
    rod({-9, -18 + flutter * 0.6f, 20}, {-19, -17 + flutter, 21}, 2.6f, k[2]);
    rlPopMatrix();
}

void Art::drawFriend(Vec2 foot, Friend who, const CritterPose& pose, float time) {
    Color skin = pal::kKatoSkin;
    Color shade = pal::kKatoShade;
    Species species = Species::CaneRat;
    CritterPose body = pose;
    switch (who) {
    case Friend::Nakato: // the twin: a pangolin too, with redder scales
        species = Species::Pangolin;
        shade = rgb(0xA8653F);
        break;
    case Friend::Mukisa: // a hare who is good at sitting still
        species = Species::Hare;
        skin = rgb(0xC9A27C);
        shade = rgb(0x96704E);
        break;
    case Friend::Apio: // a cheerful hedgehog
        species = Species::Hedgehog;
        skin = rgb(0xEBCFA8);
        shade = rgb(0x7A5A40);
        break;
    case Friend::Wanjala: // a quiet bushbaby
        species = Species::Bushbaby;
        skin = rgb(0xB0A7A0);
        shade = rgb(0x857A74);
        break;
    case Friend::Okello: // Mzee Okello, the teacher: an old tortoise
        species = Species::Tortoise;
        skin = rgb(0xB5A878);
        shade = rgb(0x857A50);
        body.squashX *= 1.15f;
        body.squashY *= 1.15f;
        break;
    case Friend::Jjajja: // the village grandmother
        skin = rgb(0xE9CBC0);
        shade = rgb(0xC49E92);
        break;
    case Friend::Opio: // a digger, always carrying food
        skin = rgb(0xEFAE98);
        shade = rgb(0xCC8670);
        break;
    case Friend::Akello: // the youngest
        skin = rgb(0xF7C6B0);
        shade = rgb(0xDE9C86);
        body.squashX *= 0.78f;
        body.squashY *= 0.78f;
        break;
    }
    drawCritter(foot, body, skin, shade, time, species);

    // What each friend wears or carries.
    const Standing here(foot, body);
    rlPushMatrix();
    rlTranslatef(0, bobOf(body, time), 0);
    solid::draw(solid::cached("wears" + std::to_string(static_cast<int>(who)), [&] {
        const auto collar = [](Color a, Color b, float size) {
            for (int i = 0; i < 16; ++i) {
                const float t = static_cast<float>(i) / 16.0f * kTau;
                ball({8.0f, -25.0f - std::cos(t) * 11.5f, std::sin(t) * 14.0f}, {size, size, size},
                     i % 2 ? a : b);
            }
        };
        switch (who) {
        case Friend::Nakato: // a woven satchel
            rod({10, -36, 6}, {-6, -14, 19}, 1.6f, rgb(0x7A4A24));
            box({-8, -12, 20}, {17, 13, 6}, rgb(0xC9A15A));
            box({-8, -14, 20.6f}, {17.4f, 3, 6}, pal::kKitenge[1][2]);
            break;
        case Friend::Mukisa: // a barkcloth waistcoat
            ball({-3, -19, 0}, {20, 16.5f, 18.6f}, rgb(0xA8552E));
            ball({1, -13, 0}, {19.5f, 11.5f, 14.5f}, mix(skin, WHITE, 0.35f));
            break;
        case Friend::Apio: // bright beads
            collar(pal::kTeal, pal::kFfene, 2.6f);
            break;
        case Friend::Wanjala: // a green scarf
            collar(rgb(0x2B9348), rgb(0x237A3B), 4.4f);
            rod({6, -18, 14}, {0, -5, 18}, 3.0f, rgb(0x2B9348));
            break;
        case Friend::Okello: // round spectacles and a walking stick
            for (const float z : {-1.0f, 1.0f})
                for (int i = 0; i < 12; ++i) {
                    const float t = static_cast<float>(i) / 12.0f * kTau;
                    ball({29.5f, -33 + std::sin(t) * 5.4f, z * 7.5f + std::cos(t) * 5.0f},
                         {1, 1.4f, 1.4f}, pal::kInk);
                }
            rod({30, 0, 20}, {26, -42, 18}, 2.0f, rgb(0x8A5A2B));
            break;
        case Friend::Jjajja:
            collar(rgb(0xE0A82E), rgb(0xB8322A), 4.6f);
            break;
        case Friend::Opio:
            ball({15, -42, 0}, {11, 6, 11}, rgb(0xD98E3A));
            break;
        case Friend::Akello:
            collar(rgb(0xD7263D), rgb(0xE8D7B0), 3.0f);
            break;
        }
    }));
    rlPopMatrix();
}

void Art::drawUmbra(Vec2 c, const UmbraPose& p, float time) {
    // A drifting cloak of smoke: a hood, and folds of cloth hanging in a ring that
    // never hold still. No face, only two ember eyes inside the hood.
    const bool asleep = p.mood == 3;
    const bool eating = p.mood == 2;
    const Color cloth = pal::kShadow;
    const Color edge = mix(pal::kShadow, pal::kShadowEdge, 0.75f);
    solid::nextModel();
    rlPushMatrix();
    rlTranslatef(c.x, c.y, 0);
    rlScalef(p.scale, p.scale, p.scale);

    if (asleep) {
        // Heavy and settled: a solid heap to stand on. 64 x 40, like its body.
        const float breathe = 1.0f + 0.025f * std::sin(time * 1.8f);
        rlScalef(1, breathe, 1);
        solid::draw(solid::cached("umbra asleep", [&] {
            ball({0, 7, 0}, {33, 13, 25}, cloth);
            ball({-10, -1, 0}, {20, 18, 20}, cloth);
            ball({11, 0, 2}, {19, 17, 19}, edge);
            ball({0, -5, 3}, {18, 15, 17}, cloth);
            for (int i = 0; i < 12; ++i) {
                const float a = static_cast<float>(i) / 12.0f * kTau;
                ball({std::cos(a) * 29, 14, std::sin(a) * 22}, {8, 6, 7}, i % 2 ? cloth : edge);
            }
        }));
        const float ember = 0.55f + 0.2f * std::sin(time * 1.8f);
        for (const float s : {-1.0f, 1.0f})
            rod({s * 9 - 3.5f, -4, 19.5f}, {s * 9 + 3.5f, -4, 19.5f}, 1.3f,
                mix(cloth, pal::kEmber, ember), 1.0f);
        rlPopMatrix();
        if (p.sleepFraction > 0.0f) { // how long until it wakes: a crown of lights going out
            constexpr int kLights = 14;
            for (int i = 0; i < kLights; ++i) {
                const float a = static_cast<float>(i) / kLights * kTau - kPi * 0.5f;
                const bool on = static_cast<float>(i) < p.sleepFraction * kLights;
                const float r = (on ? 3.4f : 1.6f) * p.scale;
                ball({c.x + std::cos(a) * 34 * p.scale,
                      c.y - (34 - 5 * std::sin(time * 2)) * p.scale, std::sin(a) * 20 * p.scale},
                     {r, r, r}, on ? pal::kFfene : pal::kShadowEdge, on ? 1.0f : 0.0f);
            }
        }
        return;
    }

    const float hurry = p.mood == 1 ? 2.4f : 1.0f;
    const float look = p.lookX;
    rlRotatef(look * 26.0f, 0, 1, 0); // it turns to what it is looking at
    solid::draw(solid::cached("umbra hood", [&] {
        ball({0, -15, 0}, {16.5f, 16, 16}, cloth);
        ball({0, 0, 0}, {15, 20, 14}, cloth);
        ball({0, -13, 7.5f}, {11.5f, 10, 9.5f}, rgb(0x050408)); // the dark inside
        ball({0, -27, -3}, {8, 6, 9}, edge);
    }));
    constexpr int kFolds = 14;
    for (int i = 0; i < kFolds; ++i) {
        const float a = static_cast<float>(i) / kFolds * kTau;
        const float spread = (eating ? 1.35f + 0.3f * p.chew : 1.0f) * (p.full ? 1.18f : 1.0f);
        const float sway = std::sin(time * 2.6f * hurry + a * 2.0f) * 3.5f;
        const float hem = 22.0f + std::sin(time * 3.1f + a * 3.0f) * 4.5f;
        const Vec3 top{std::cos(a) * 11, -12, std::sin(a) * 10};
        const Vec3 low{std::cos(a) * 24 * spread + sway, hem, std::sin(a) * 20 * spread};
        rod(top, low, 5.6f, i % 2 ? cloth : edge);
        ball(low, {6.2f, 7.5f, 6.2f}, i % 2 ? cloth : edge);
    }
    if (p.full) ball({0, 6, 0}, {22, 17, 19}, cloth);
    if (eating) // the inside glows while it swallows the paint
        ball({0, 6, 14}, {9 + 4 * p.chew, 8 + 4 * p.chew, 7}, pal::kEmber, 1.0f);
    for (int i = 0; i < 5; ++i) { // wisps peeling away
        const float f = std::fmod(time * 0.45f * hurry + static_cast<float>(i) / 5.0f, 1.0f);
        const float r = 6.0f * (1.0f - f);
        ball({-18.0f + 36.0f * hash01(i, 7) - look * 14 * f, 24 + 20 * f, 8 - 16 * hash01(i, 8)},
             {r, r, r}, edge);
    }
    // The eyes flare when it wants something, and droop when it is full.
    const float flare = p.mood == 1 || p.mood == 4 ? 1.35f : 1.0f;
    const float blink = std::fmod(time, 4.3f) < 0.12f ? 0.15f : 1.0f;
    const float tall = (p.full ? 1.7f : 3.4f) * blink * flare;
    for (const float s : {-1.0f, 1.0f}) {
        ball({s * 5.6f, -13.5f, 16.0f}, {3.5f * flare, tall + 0.6f, 2.0f}, pal::kEmber, 1.0f);
        ball({s * 5.6f, -13.5f, 17.4f}, {1.7f * flare, tall * 0.6f, 1.4f}, rgb(0xFFE6A8), 1.0f);
    }
    rlPopMatrix();
}

void Art::drawTether(Vec2 from, Vec2 to, float time, float alpha) {
    // A drooping, rippling thread of beads between Kato and Umbra.
    constexpr int kBeads = 12;
    for (int i = 1; i < kBeads; ++i) {
        const float t = static_cast<float>(i) / kBeads;
        Vec2 p = lerp(from, to, t);
        p.y += std::sin(t * kPi) * 18.0f;
        p.x += std::sin(time * 4.0f + t * 9.0f) * 2.5f * std::sin(t * kPi);
        const float r = (2.6f - 1.4f * t) * alpha;
        ball({p.x, p.y, -4.0f}, {r, r, r}, pal::kShadowEdge);
    }
}

void Art::drawFfene(Vec2 c, float time, float scale) {
    const float bob = std::sin(time * 3.0f) * 3.0f;
    solid::nextModel();
    rlPushMatrix();
    rlTranslatef(c.x, c.y + bob, 0);
    rlRotatef(time * 50.0f, 0, 1, 0);
    rlScalef(scale, scale, scale);
    solid::draw(
        solid::cached("ffene",
                      [] {
                          ball({0, 0, 0}, {10.5f, 13.5f, 10.5f}, pal::kFfene);
                          for (int row = -3; row <= 3; ++row) // its knobbly skin
                              for (int i = 0; i < 9; ++i) {
                                  const float v = static_cast<float>(row) * 0.4f;
                                  const float a =
                                      (static_cast<float>(i) + (row % 2 ? 0.5f : 0.0f)) / 9 * kTau;
                                  ball({std::cos(a) * std::cos(v) * 10.4f, std::sin(v) * 13.4f,
                                        std::sin(a) * std::cos(v) * 10.4f},
                                       {2, 2, 2}, (i + row) % 2 ? rgb(0xE29A12) : rgb(0xF7C646));
                              }
                          rod({0, -12, 0}, {2, -19, 0}, 1.8f, rgb(0x7A4A24));
                          ball({6, -18, 0}, {5.5f, 1.4f, 3}, pal::kMatooke);
                      }),
        WHITE, 0.25f);
    rlPopMatrix();
}

void Art::drawTuber(Vec2 c, float time, float scale) {
    const float bob = std::sin(time * 2.6f) * 2.0f * scale;
    solid::nextModel();
    rlPushMatrix();
    rlTranslatef(c.x, c.y + bob, 0);
    rlRotatef(std::sin(time * 0.9f) * 35.0f, 0, 1, 0);
    rlRotatef(-18.0f, 0, 0, 1);
    rlScalef(scale, scale, scale);
    solid::draw(solid::cached(
                    "tuber",
                    [] {
                        ball({0, 0, 0}, {13.5f, 7.8f, 8.2f}, rgb(0xA8425C));
                        ball({8, 1, 0}, {8, 5.2f, 5.6f}, rgb(0xB9506A));
                        cone({13, 1, 0}, {23, 4, 0}, 3.2f, rgb(0xA8425C));
                        for (int i = 0; i < 4; ++i)
                            ball({-6.0f + 5.0f * static_cast<float>(i), i % 2 ? -5.0f : 2.0f, 6.6f},
                                 {1.1f, 0.8f, 1.1f}, rgb(0x6E2238));
                        for (int i = 0; i < 4; ++i) {
                            const float a = static_cast<float>(i) / 4 * kTau + 0.4f;
                            rod({-11, -3, 0}, {-17, -9 + 3 * std::cos(a), 7 * std::sin(a)}, 0.9f,
                                pal::kLeafDark);
                            ball({-19, -10 + 4 * std::cos(a), 8 * std::sin(a)}, {5.5f, 2.2f, 4.2f},
                                 i % 2 ? rgb(0x4E8C3A) : rgb(0x66A84A));
                        }
                    }),
                WHITE, 0.18f);
    rlPopMatrix();
}

void Art::drawBubble(Vec2 tail, Bubble what, float alpha, float time) {
    if (alpha <= 0.01f) return;
    const bool wide = what == Bubble::Trade;
    const float w = wide ? 96.0f : 56.0f;
    const float h = 46.0f;
    const float pop = 1.0f + 0.04f * std::sin(time * 5.0f);
    const Rect r{tail.x - w * 0.5f * pop, tail.y - 14 - h * pop, w * pop, h * pop};
    // Outline, then fill, then the little tail pointing at the speaker.
    DrawRectangleRounded(rr(r.expanded(2.5f)), 0.6f, 8, fade(pal::kInk, alpha));
    DrawTriangle({tail.x - 9, r.bottom() - 1}, {tail.x + 1, tail.y + 2},
                 {tail.x + 9, r.bottom() - 1}, fade(pal::kInk, alpha));
    DrawRectangleRounded(rr(r), 0.6f, 8, fade(pal::kCream, alpha));
    DrawTriangle({tail.x - 6, r.bottom() - 2}, {tail.x + 1, tail.y - 1},
                 {tail.x + 6, r.bottom() - 2}, fade(pal::kCream, alpha));
    const Vec2 c = r.center();
    switch (what) {
    case Bubble::Hello: {
        const float wave = std::sin(time * 8.0f) * 0.35f;
        rlPushMatrix();
        rlTranslatef(c.x, c.y + 10, 0);
        rlRotatef(wave * RAD2DEG, 0, 0, 1);
        Ui::icon(Icon::Hand, {0, -10}, 30, fade(pal::kInk, alpha));
        rlPopMatrix();
        break;
    }
    case Bubble::WantsFood:
        drawTuber({c.x, c.y + 1}, time, 0.85f);
        break;
    case Bubble::Trade: { // tuber -> paint drop: "share food, and I'll share paint"
        drawTuber({c.x - 26, c.y + 1}, time, 0.7f);
        DrawLineEx({c.x - 8, c.y}, {c.x + 6, c.y}, 3.0f, fade(pal::kInk, alpha));
        DrawTriangle({c.x + 4, c.y - 6}, {c.x + 4, c.y + 6}, {c.x + 12, c.y},
                     fade(pal::kInk, alpha));
        const Vec2 d{c.x + 28, c.y + 3};
        const Color paint = pal::kKitenge[static_cast<int>(time * 1.5f) % 5][0];
        DrawCircleV(rv(d), 9.5f, fade(pal::kInk, alpha));
        DrawTriangle({d.x - 8.5f, d.y - 3}, {d.x + 8.5f, d.y - 3}, {d.x, d.y - 19},
                     fade(pal::kInk, alpha));
        DrawCircleV(rv(d), 8, fade(paint, alpha));
        DrawTriangle({d.x - 7, d.y - 3}, {d.x + 7, d.y - 3}, {d.x, d.y - 16.5f},
                     fade(paint, alpha));
        DrawCircleV({d.x - 3, d.y - 2}, 2, fade(WHITE, 0.6f * alpha));
        break;
    }
    case Bubble::Listens: { // an ear, and a small heart
        const Vec2 e{c.x - 7, c.y};
        DrawRing(rv(e), 8.5f, 12.0f, -200, 60, 24, fade(pal::kInk, alpha));
        DrawLineEx({e.x + 5, e.y + 9}, {e.x - 1, e.y + 15}, 3.4f, fade(pal::kInk, alpha));
        DrawRing({e.x + 1, e.y}, 3.0f, 5.2f, -180, 60, 16, fade(pal::kInk, alpha));
        Ui::icon(Icon::Heart, {c.x + 14, c.y + 3}, 15 + 2 * std::sin(time * 5.0f),
                 fade(pal::kDawnPink, alpha));
        break;
    }
    case Bubble::Presses: { // sharp marks all round a finger that points
        for (int i = 0; i < 7; ++i) {
            const float ang = kPi + static_cast<float>(i) / 6.0f * kPi;
            const float jab = 13.0f + 3.0f * std::sin(time * 14.0f + static_cast<float>(i) * 2.0f);
            DrawLineEx({c.x + std::cos(ang) * 11, c.y + 6 + std::sin(ang) * 11},
                       {c.x + std::cos(ang) * (jab + 6), c.y + 6 + std::sin(ang) * (jab + 6)}, 3.0f,
                       fade(pal::kBad, alpha));
        }
        DrawRectangleRounded({c.x - 9, c.y + 2, 15, 11}, 0.5f, 6, fade(pal::kInk, alpha));
        DrawRectangleRounded({c.x - 9, c.y + 2, 24, 5}, 0.9f, 6, fade(pal::kInk, alpha));
        break;
    }
    case Bubble::NeedFood: { // an empty basket, with a blinking tuber above it
        for (int i = 0; i < 9; ++i) {
            const float y = c.y + 2 + static_cast<float>(i) * 1.6f;
            const float half = 15.0f - static_cast<float>(i) * 0.7f;
            DrawLineEx({c.x - half, y}, {c.x + half, y}, 1.8f,
                       fade(i % 3 == 0 ? pal::kInk : rgb(0xC9A15A), alpha));
        }
        if (std::fmod(time, 1.0f) < 0.6f) drawTuber({c.x, c.y - 9}, time, 0.62f);
        break;
    }
    case Bubble::Thanks:
        Ui::icon(Icon::Heart, c, 30 + 3 * std::sin(time * 6.0f), fade(pal::kDawnPink, alpha));
        break;
    }
}

void Art::villageHome(Vec3 f, int style) {
    // A painted earth house: pale clay walls with ochre, charcoal and white bands,
    // wooden beams, and a fire glowing in the doorway.
    static const Color kClay[3] = {rgb(0xC48F62), rgb(0xB57C52), rgb(0xCF9E6A)};
    static const Color kOchre[3] = {rgb(0xA8442A), rgb(0x963624), rgb(0xB24E30)};
    const Color clay = kClay[style % 3];
    const Color ochre = kOchre[style % 3];
    const Color charcoal = rgb(0x33221A);
    const Color chalk = rgb(0xF4EAD6);
    const float w = 168.0f;
    const float h = 132.0f;
    const float front = f.z; // the wall people stand in front of
    const float back = f.z - 90.0f;
    const float mid = (front + back) * 0.5f;
    const float side = (w - 56.0f) * 0.5f;
    for (const float s : {-1.0f, 1.0f}) // the wall, left and right of the door
        box({f.x + s * (28 + side * 0.5f), f.y - h * 0.5f, mid}, {side, h, front - back}, clay);
    box({f.x, f.y - 103, mid}, {57, 58, front - back}, clay);
    box({f.x, f.y - h - 2, mid}, {w + 10, 8, front - back + 10}, mix(clay, WHITE, 0.15f));
    for (int i = 0; i < 6; ++i) // beams
        rod({f.x - 70 + 28.0f * static_cast<float>(i), f.y - h + 12, back},
            {f.x - 70 + 28.0f * static_cast<float>(i), f.y - h + 12, front + 13}, 3.6f,
            rgb(0x6A4424));
    box({f.x, f.y - 100, front + 1}, {w - 4, 22, 3}, ochre);
    for (int i = 0; i < 11; ++i) {
        const float x = f.x - 70 + 14.0f * static_cast<float>(i);
        cone({x, f.y - 92, front + 2}, {x, f.y - 109, front + 2}, 5.6f, i % 2 ? charcoal : chalk);
    }
    for (const float s : {-1.0f, 1.0f})
        for (int i = 0; i < 3; ++i) {
            const Vec3 at{f.x + s * (39 + 15.0f * static_cast<float>(i)), f.y - 30, front + 1};
            ball(at, {5.5f, 5.5f, 2.5f}, i % 2 ? ochre : chalk);
            ball({at.x, at.y + 15, at.z}, {3, 3, 2}, charcoal);
        }
    for (const float s : {-1.0f, 1.0f})
        rod({f.x + s * 29, f.y, front + 1}, {f.x + s * 29, f.y - 74, front + 1}, 3.4f, chalk);
    rod({f.x - 31, f.y - 75, front + 1}, {f.x + 31, f.y - 75, front + 1}, 3.4f, chalk);
    box({f.x, f.y - 37, back + 24}, {56, 74, 4}, rgb(0x8A4420)); // firelit inside
    ball({f.x, f.y - 8, back + 40}, {10, 12, 8}, pal::kDawn);
    for (int i = 0; i < 4; ++i)
        ball({f.x + w * 0.5f - 24 + 9.0f * static_cast<float>(i % 3),
              f.y - 5 - 7.0f * static_cast<float>(i / 3), front + 14},
             {6.5f, 4, 5}, rgb(0xA8425C));
    ball({f.x - w * 0.5f + 20, f.y - 6, front + 14}, {10, 7, 10}, rgb(0xD98E3A));
}

void Art::matooke(Vec3 f, float height, int seed) {
    const float stem = height * 0.62f;
    rod(f, {f.x, f.y - stem * 0.6f, f.z}, height * 0.062f, rgb(0x8A9650));
    rod({f.x, f.y - stem * 0.55f, f.z}, {f.x, f.y - stem, f.z}, height * 0.05f, rgb(0x9DAE5A));
    const int leaves = 9;
    for (int i = 0; i < leaves; ++i) {
        const float a = (static_cast<float>(i) + 0.5f * hash01(seed, i)) / leaves * kTau;
        const Color green = mix(rgb(0x3E8432), rgb(0x86C452), hash01(seed, i + 20));
        const float reach = height * (0.52f + 0.14f * hash01(seed, i + 40));
        const float rise = height * (0.34f + 0.16f * hash01(seed, i + 60));
        // A long paddle that rises, arches over and droops, in five joined pieces.
        const auto spine = [&](float t) {
            return Vec3{f.x + std::cos(a) * reach * t,
                        f.y - stem - rise * std::sin(t * kPi * 0.72f) + height * 0.16f * t * t,
                        f.z + std::sin(a) * reach * t};
        };
        for (int k = 0; k < 5; ++k) {
            const float t0 = static_cast<float>(k) / 5.0f;
            const float wide = height * 0.19f * std::sin((0.16f + t0 * 0.74f) * kPi);
            solid::leaf(spine(std::max(0.0f, t0 - 0.09f)), spine(t0 + 0.29f), wide, height * 0.012f,
                        mix(green, WHITE, k % 2 ? 0.06f : 0.0f));
        }
    }
    for (int i = 0; i < 9; ++i) { // a bunch of green bananas
        const float a = static_cast<float>(i) * 2.1f;
        ball({f.x + height * 0.10f + height * 0.03f * std::cos(a),
              f.y - stem * 0.86f + height * 0.02f * static_cast<float>(i),
              f.z + height * (0.05f + 0.03f * std::sin(a))},
             {height * 0.02f, height * 0.035f, height * 0.02f}, rgb(0xA9C957));
    }
}

} // namespace lumbra
