// =============================================================================
//  platform/Scenery.cpp — the outdoors in 3D, from balls, boxes and cones.
//
//  A hill is one very large ball that is mostly under the ground. A cloud is
//  seven balls. Far things are placed far away (a large negative z), and the
//  camera makes them small and slow by itself: that is real parallax.
// =============================================================================
#include "platform/Scenery.hpp"

#include "core/MathUtil.hpp"
#include "core/Rng.hpp"
#include "platform/Art.hpp"
#include "platform/Gfx.hpp"
#include "platform/Solid.hpp"

#include <cmath>
#include <string>

namespace lumbra::scenery {

using namespace gfx;
using solid::ball;
using solid::box;
using solid::cone;
using solid::rod;

void sky(const Rect& f, bool sunrise, float drain) {
    const auto wash = [&](Color c) {
        const auto g = static_cast<unsigned char>(0.3f * c.r + 0.59f * c.g + 0.11f * c.b);
        return mix(c, {g, g, g, 255}, drain * 0.85f);
    };
    const Color top = wash(sunrise ? rgb(0x46326E) : rgb(0x6CB4DC));
    const Color low = wash(sunrise ? rgb(0xFFB070) : rgb(0xF2EBC4));
    DrawRectangleGradientV(static_cast<int>(f.x), static_cast<int>(f.y), static_cast<int>(f.w),
                           static_cast<int>(f.h), top, low);
}

void hills(float cx, float floor, float time, bool sunrise) {
    const Color sun = sunrise ? rgb(0xFFD58A) : rgb(0xFFF4C8);
    ball({cx + (sunrise ? 900.0f : -1100.0f), floor - (sunrise ? 420.0f : 1020.0f), -3600},
         {210, 210, 60}, sun, 1.0f);
    for (int i = 0; i < 4; ++i) { // clouds drift slowly
        const float x =
            std::fmod(static_cast<float>(i) * 1350.0f + time * 14.0f, 5400.0f) - 2700.0f;
        rlPushMatrix();
        rlTranslatef(cx + x, floor - 860.0f - 190.0f * hash01(i, 3), -3000);
        solid::draw(solid::cached("cloud",
                                  [] {
                                      for (int k = 0; k < 7; ++k)
                                          ball({-180.0f + 60.0f * static_cast<float>(k),
                                                22.0f * hash01(k, 4), 30.0f * hash01(k, 6)},
                                               {70 + 30 * hash01(k, 5), 42 + 26 * hash01(k, 7), 46},
                                               WHITE);
                                  }),
                    sunrise ? rgb(0xFFC9A0) : WHITE, 0.55f);
        rlPopMatrix();
    }
    // The hills stay with the camera in large steps, so they never run out.
    const float step = 1400.0f;
    rlPushMatrix();
    rlTranslatef(std::floor(cx * 0.35f / step) * step + cx * 0.65f, floor, 0);
    solid::draw(solid::cached("hills",
                              [] {
                                  for (int i = -4; i <= 5; ++i) {
                                      const float x = static_cast<float>(i) * 700.0f;
                                      ball({x + 300.0f * hash01(i, 11), 420, -2300},
                                           {760, 820 + 260 * hash01(i, 12), 420},
                                           mix(rgb(0x6FA457), rgb(0x8FBE6A), hash01(i, 13)));
                                      ball({x + 260.0f * hash01(i, 21), 330, -1150},
                                           {560, 470 + 150 * hash01(i, 22), 330},
                                           mix(rgb(0x4F8C3C), rgb(0x6DA84C), hash01(i, 23)));
                                  }
                              }),
                sunrise ? rgb(0xE8C8B8) : WHITE);
    rlPopMatrix();
}

void ground(float x0, float x1, float floor, float front) {
    const float mid = (x0 + x1) * 0.5f;
    const float w = x1 - x0;
    const float back = -560.0f;
    box({mid, floor + 160, (front + back) * 0.5f}, {w, 320, front - back}, pal::kSoil);
    box({mid, floor + 5, (front + back) * 0.5f}, {w, 11, front - back + 6}, rgb(0x78B34C));
}

void matooke(Vec3 foot, float height, int seed) {
    rlPushMatrix();
    rlTranslatef(foot.x, foot.y, foot.z);
    rlScalef(height / 100.0f, height / 100.0f, height / 100.0f);
    solid::draw(solid::cached("matooke" + std::to_string(seed % 4),
                              [&] { Art::matooke({0, 0, 0}, 100.0f, seed % 4); }));
    rlPopMatrix();
}

void store(float x, float floor, bool broken, int food, float time) {
    rlPushMatrix();
    rlTranslatef(x, floor, -46);
    solid::draw(solid::cached(broken ? "store broken" : "store", [&] {
        for (const float dx : {-60.0f, 60.0f})
            for (const float dz : {-40.0f, 40.0f})
                rod({dx, 0, dz}, {dx, -44, dz}, 6, rgb(0x6A4424));
        const Color wall = rgb(0xCF9E68);
        box({0, -42, 0}, {176, 10, 120}, rgb(0x8A5A2B));
        box({0, -104, -52}, {168, 124, 8}, wall);
        for (const float s : {-1.0f, 1.0f})
            box({s * 82, -104, 0}, {8, 124, 110}, wall);
        box({0, -57, 54}, {168, 26, 6}, wall); // a low front, so you can see inside
        for (int i = 0; i < 5; ++i)
            rod({-80, -76 - 22.0f * static_cast<float>(i), -47},
                {80, -76 - 22.0f * static_cast<float>(i), -47}, 2.4f, rgb(0x9C6B35));
        const Vec3 peak{broken ? 34.0f : 0.0f, broken ? -222.0f : -250.0f, 0};
        for (int i = 0; i < 20; ++i) { // thatch, slipped to one side when broken
            const float a = static_cast<float>(i) / 20 * kTau;
            if (broken && i > 11 && i < 16) continue;
            const Vec3 eave{std::cos(a) * 118 + peak.x, -150 + (broken ? std::cos(a) * 24 : 0.0f),
                            std::sin(a) * 88};
            rod(eave, peak, 13, i % 2 ? rgb(0xC79E48) : rgb(0xAD8738));
        }
        if (broken)
            for (int i = 0; i < 5; ++i)
                rod({-60 + 26.0f * static_cast<float>(i), -60, 60},
                    {-74 + 34.0f * static_cast<float>(i), -18 * hash01(i, 3), 92}, 4,
                    rgb(0x9C6B35));
    }));
    rlPopMatrix();
    for (int i = 0; i < food; ++i) {
        rlPushMatrix();
        rlTranslatef(0, 0, -66.0f + 26.0f * static_cast<float>(i % 2));
        Art::drawTuber({x - 58 + 29.0f * static_cast<float>(i % 5),
                        floor - 76 - 21.0f * static_cast<float>(i / 5)},
                       time * 0.2f, 1.15f);
        rlPopMatrix();
    }
}

void basket(Vec3 f, float size, int food, float time) {
    rlPushMatrix();
    rlTranslatef(f.x, f.y, f.z);
    rlScalef(size, size, size);
    solid::draw(solid::cached("basket", [] {
        for (int row = 0; row < 8; ++row)
            for (int i = 0; i < 18; ++i) {
                const float a = (static_cast<float>(i) + (row % 2 ? 0.5f : 0.0f)) / 18 * kTau;
                const float r = 24.0f + 1.9f * static_cast<float>(row);
                ball({std::cos(a) * r, -4 - 5.6f * static_cast<float>(row), std::sin(a) * r * 0.8f},
                     {5.4f, 3.6f, 5.4f},
                     row % 3 == 2 ? rgb(0x8A6A32) : (i % 2 ? rgb(0xD2AC66) : rgb(0xBE9750)));
            }
        box({0, -4, 0}, {40, 6, 32}, rgb(0x8A6A32));
    }));
    for (int i = 0; i < food; ++i) {
        rlPushMatrix();
        rlTranslatef(0, 0, -14.0f + 14.0f * static_cast<float>(i % 3));
        Art::drawTuber(
            {-20.0f + 13.0f * static_cast<float>(i % 4), -42.0f - 7.5f * static_cast<float>(i / 3)},
            time * 0.2f, 0.95f);
        rlPopMatrix();
    }
    rlPopMatrix();
}

void fire(float x, float floor, float time) {
    for (int i = 0; i < 3; ++i) {
        const float a = static_cast<float>(i) * 2.1f;
        rod({x - 20 * std::cos(a), floor - 4, 20 * std::sin(a)},
            {x + 20 * std::cos(a), floor - 7, -20 * std::sin(a)}, 4.5f, rgb(0x6A4424));
    }
    for (int i = 0; i < 5; ++i) {
        const float h = 34.0f + 14.0f * std::sin(time * 8 + static_cast<float>(i) * 2);
        const float fx = x - 16 + 8.0f * static_cast<float>(i);
        cone({fx, floor - 6, 6.0f * std::sin(static_cast<float>(i) * 2)},
             {fx + 3 * std::sin(time * 6), floor - 6 - h, 0}, 8,
             i % 2 ? rgb(0xFFD05A) : pal::kEmber, 1.0f);
    }
}

void brambles(const Rect& whole, const Rect& left, float time, float shiver) {
    if (left.w < 2.0f) return;
    const float x = left.center().x + shiver;
    box({x, left.center().y, -4}, {left.w * 0.72f, left.h, 50},
        mix(pal::kShadow, pal::kShadowEdge, 0.25f));
    const int n = static_cast<int>(whole.h / 17.0f);
    for (int i = 0; i < n; ++i) {
        const float y = whole.y + 9.0f + static_cast<float>(i) * 17.0f;
        const float half = left.w * 0.5f;
        const float a = 12.0f * (hash01(i, 3) - 0.5f);
        rod({x - half, y + a, 24}, {x + half, y - a - 7, 30}, 3.4f, rgb(0x6E6678));
        rod({x - half, y - 7, 31}, {x + half, y + 6, 25}, 2.6f, pal::kShadowEdge);
        cone({x + half * (2 * hash01(i, 5) - 1) * 0.8f, y, 28},
             {x + half * (2 * hash01(i, 6) - 1), y - 9, 44}, 3, rgb(0x8A8296));
        const float ex = whole.x + whole.w * (0.2f + 0.6f * hash01(i, 8));
        if (ex > left.x && ex < left.right())
            ball({ex + shiver, y + 3, 33}, {3.4f, 3.4f, 3.4f},
                 mix(rgb(0x7A2E12), pal::kEmber,
                     0.6f + 0.4f * std::sin(time * 2.0f + static_cast<float>(i))),
                 1.0f);
    }
}

} // namespace lumbra::scenery
