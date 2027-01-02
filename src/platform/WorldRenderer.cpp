// =============================================================================
//  platform/WorldRenderer.cpp — draws the level, from the back to the front.
//
//  It may look at the World but never change it (everything is const). The ground
//  is baked into one model when the level starts, because drawing one big model is
//  far cheaper than drawing hundreds of blocks sixty times a second.
// =============================================================================
#include "platform/WorldRenderer.hpp"

#include "core/Easing.hpp"
#include "core/Letterbox.hpp"
#include "core/MathUtil.hpp"
#include "core/Rng.hpp"
#include "game/Tuning.hpp"
#include "platform/Art.hpp"
#include "platform/Gfx.hpp"
#include "platform/Scenery.hpp"
#include "platform/Solid.hpp"
#include "platform/Ui.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cmath>

namespace lumbra {

using namespace gfx;
using tuning::kTile;

namespace {
// 1.2x: characters read clearly on a 6.7" phone; the camera follows vertically.
constexpr float kWorldZoom = 1.2f;
constexpr float kFront = 60.0f;  // how far the ground comes towards you...
constexpr float kBack = -150.0f; // ...and how far it goes back

} // namespace

// -----------------------------------------------------------------------------
//  Camera
// -----------------------------------------------------------------------------
View3D WorldRenderer::view() const {
    View3D v;
    // Screen shake: smooth pseudo-random offsets, stronger as "trauma" grows
    // (the square makes small shakes subtle and big ones dramatic).
    const float t = shake_ * shake_;
    const float sx = (hash01(static_cast<int>(time_ * 40.0f), 1) - 0.5f) * 2.0f;
    const float sy = (hash01(static_cast<int>(time_ * 40.0f), 2) - 0.5f) * 2.0f;
    v.target = {cam_.x + sx * 14.0f * t, cam_.y + sy * 10.0f * t};
    v.height = kVirtualHeight / kWorldZoom;
    v.lean = lean_;
    return v;
}

Vec2 WorldRenderer::screenToWorld(Vec2 v) const {
    return view().toWorld(v);
}

Vec2 WorldRenderer::worldToScreen(Vec2 w) const {
    return view().toScreen({w.x, w.y, 0.0f});
}

void WorldRenderer::addShake(float amount) {
    shake_ = std::min(1.0f, shake_ + amount);
}

// -----------------------------------------------------------------------------
//  Level setup
// -----------------------------------------------------------------------------
void WorldRenderer::setLevel(const World& world) {
    const Level& l = world.level();
    particles_.clear();
    shake_ = 0.0f;
    deathFlash_ = 0.0f;
    upset_ = glad_ = 0.0f;
    lastFruit_ = 0;
    squashX_ = squashY_ = 1.0f;

    // Snap the camera to Kato so a restart does not swoop across the level.
    const float halfW = kVirtualWidth * 0.5f / kWorldZoom;
    const float halfH = kVirtualHeight * 0.5f / kWorldZoom;
    const Vec2 k = world.player().body.box.center();
    cam_.x =
        l.widthPx() <= halfW * 2 ? l.widthPx() * 0.5f : clampv(k.x, halfW, l.widthPx() - halfW);
    cam_.y =
        l.heightPx() <= halfH * 2 ? l.heightPx() * 0.5f : clampv(k.y, halfH, l.heightPx() - halfH);

    lean_ = 0.0f;
    // Outdoors, unless most of the third row is solid: then it is a tunnel.
    int roof = 0;
    for (int c = 0; c < l.cols; ++c)
        roof += l.at(c, 3) == TileType::Soil ? 1 : 0;
    outdoors_ = roof < l.cols / 2;
    gates_.clear();
    for (int r = 0; r < l.rows; ++r)
        for (int c = 0; c < l.cols; ++c) {
            if (l.at(c, r) == TileType::Gate && l.at(c, r - 1) != TileType::Gate) {
                int n = 0;
                while (l.at(c, r + n) == TileType::Gate)
                    ++n;
                // A one-tile-high gate with gate neighbours is a trapdoor in the floor.
                const bool hatch = n == 1 && (l.at(c - 1, r) == TileType::Gate ||
                                              l.at(c + 1, r) == TileType::Gate);
                gates_.push_back({c, r, n, hatch});
            }
        }
    bakeLevel(world);
}

void WorldRenderer::bakeLevel(const World& world) {
    const Level& l = world.level();
    // Solid to the EYE. Outdoors, the map's frame (its top row and side walls) is
    // not drawn as a box in the sky; and the ground goes on past both ends.
    const auto solidAt = [&](int c, int r) {
        const int cc = clampv(c, 0, l.cols - 1);
        const bool edge = c <= 0 || c >= l.cols - 1;
        if (r >= l.rows) return l.at(cc, l.rows - 1) == TileType::Soil;
        if (r < 0) return !outdoors_;
        if (outdoors_ && (r == 0 || (edge && r < l.rows - 3))) return false;
        return l.at(cc, r) == TileType::Soil;
    };
    const Color top = outdoors_ ? rgb(0x78B34C) : mix(pal::kSoilLight, WHITE, 0.10f);
    const Color wallColor = outdoors_ ? rgb(0x6A3220) : rgb(0x59405E); // dusk in the hill

    level_ = solid::bake([&] {
        constexpr int kPast = 16; // columns of ground beyond each end of the map
        for (int r = -4; r < l.rows + 5; ++r)
            for (int c = -kPast; c < l.cols + kPast; ++c) {
                const float x0 = static_cast<float>(c) * kTile;
                const float y0 = static_cast<float>(r) * kTile;
                const float x1 = x0 + kTile;
                const float y1 = y0 + kTile;
                if (!solidAt(c, r)) {
                    // Behind an empty place: the back wall of a tunnel or a pit.
                    if (!outdoors_ || r >= l.rows - 3) {
                        const float shade = outdoors_ ? 0.55f : 0.25f + 0.2f * hash01(c, r, 2);
                        solid::quad({x0, y0, kBack}, {x1, y0, kBack}, {x1, y1, kBack},
                                    {x0, y1, kBack}, {0, 0, 1}, mix(wallColor, pal::kNight, shade));
                        if (hash01(c, r, 3) < 0.16f)
                            solid::ball({x0 + 24, y0 + 24, kBack}, {7 + 8 * hash01(c, r, 4), 6, 5},
                                        mix(wallColor, rgb(0xA890B8), 0.30f));
                    }
                    continue;
                }
                const float deep = clampv((y0 - 560.0f) / 420.0f, 0.0f, 1.0f);
                const Color face = mix(mix(pal::kSoil, WHITE, 0.10f), pal::kSoilDark, deep * 0.8f);
                solid::quad({x0, y0, kFront}, {x1, y0, kFront}, {x1, y1, kFront}, {x0, y1, kFront},
                            {0, 0, 1}, face);
                if (!solidAt(c, r - 1)) { // the top: grass outdoors, packed earth inside
                    solid::box({x0 + 24, y0 + 5, (kFront + kBack) * 0.5f},
                               {kTile, 10, kFront - kBack + 8}, top);
                    for (int k = 0; k < 4; ++k) { // tufts of grass, at the back and the front
                        if (hash01(c, r, 30 + k) > (outdoors_ ? 0.75f : 0.28f)) continue;
                        const float z = k % 2 ? 38.0f + 20.0f * hash01(c, k, 31)
                                              : -40.0f - 90.0f * hash01(c, k, 32);
                        const float gx = x0 + 6 + 36 * hash01(c, r, 33 + k);
                        for (int b2 = -1; b2 <= 1; ++b2)
                            solid::cone({gx + 2.5f * static_cast<float>(b2), y0 + 1, z},
                                        {gx + 6.0f * static_cast<float>(b2),
                                         y0 - 9 - 8 * hash01(c, k, 34), z},
                                        2.0f, b2 ? rgb(0x5E9A34) : rgb(0x8CC257));
                    }
                    if (outdoors_ && hash01(c, r, 41) < 0.16f) // a flower
                        solid::ball({x0 + 24, y0 - 9, -60.0f - 50 * hash01(c, r, 42)}, {4, 4, 4},
                                    hash01(c, r, 43) < 0.5f ? rgb(0xFFD23F) : rgb(0xF27B9B));
                }
                if (!solidAt(c, r + 1)) { // underneath, with roots hanging down
                    solid::quad({x0, y1, kBack}, {x1, y1, kBack}, {x1, y1, kFront},
                                {x0, y1, kFront}, {0, 1, 0}, pal::kSoilDark);
                    for (int k = 0; k < 2; ++k)
                        if (hash01(c, r, 50 + k) < 0.45f) {
                            const float rx = x0 + 48 * hash01(c, r, 52 + k);
                            const float rz = -110.0f + 90.0f * hash01(c, r, 54 + k);
                            solid::cone({rx, y1 - 2, rz},
                                        {rx + 12 * (hash01(c, r, 56 + k) - 0.5f),
                                         y1 + 16 + 44 * hash01(c, r, 58 + k), rz},
                                        3.4f, rgb(0x6B3A22));
                        }
                }
                if (!solidAt(c - 1, r))
                    solid::quad({x0, y0, kBack}, {x0, y0, kFront}, {x0, y1, kFront},
                                {x0, y1, kBack}, {-1, 0, 0}, face);
                if (!solidAt(c + 1, r))
                    solid::quad({x1, y0, kBack}, {x1, y0, kFront}, {x1, y1, kFront},
                                {x1, y1, kBack}, {1, 0, 0}, face);
                for (int k = 0; k < 2; ++k) // stones in the earth
                    if (hash01(c, r, 10 + k) < 0.30f)
                        solid::ball({x0 + 6 + 36 * hash01(c, r, 20 + k),
                                     y0 + 14 + 28 * hash01(c, r, 22 + k), kFront},
                                    {3 + 4 * hash01(c, r, 24 + k), 3 + 2 * hash01(c, r, 26 + k), 3},
                                    hash01(c, r, 28 + k) < 0.5f ? rgb(0xC87850) : rgb(0x6E3018));
            }
        // Thorns (amaggwa): a bed of spikes across the whole depth of the pit.
        for (int r = 0; r < l.rows; ++r)
            for (int c = 0; c < l.cols; ++c) {
                if (l.at(c, r) != TileType::Thorns) continue;
                const Rect t = Level::tileRect(c, r);
                for (int k = 0; k < 9; ++k) {
                    const float x = t.x + 5 + 38 * hash01(c, k, 5);
                    const float z = -62.0f + 13.5f * static_cast<float>(k);
                    const Vec3 tip{x + 12 * (hash01(c, k, 7) - 0.5f),
                                   t.y + 20 - 10 * hash01(c, k, 6), z};
                    solid::cone({x, t.bottom(), z}, tip, 5.0f, rgb(0x5B7034));
                    solid::ball(tip, {2.2f, 3.2f, 2.2f}, rgb(0xFF6A4D), 0.5f); // red: keep away
                }
                solid::rod({t.x - 2, t.bottom() - 8, 30}, {t.right() + 2, t.bottom() - 12, 20}, 4,
                           rgb(0x465A28));
            }
        int style = 0;
        const auto home = [&](Vec2 foot) { Art::villageHome({foot.x, foot.y, -50.0f}, style++); };
        for (const auto& m : l.villagers)
            home(m.foot);
        home(l.friendFoot); // the others are met on the way, outside
    });
}

// -----------------------------------------------------------------------------
//  Events -> presentation
// -----------------------------------------------------------------------------
void WorldRenderer::onEvents(const World& world) {
    for (const auto& e : world.events()) {
        switch (e.type) {
        case EventType::Jump:
            squashX_ = 0.72f;
            squashY_ = 1.32f;
            particles_.dust(e.pos, 6, 0.8f);
            break;
        case EventType::Land: {
            const float k = clampv(e.strength / 900.0f, 0.2f, 1.0f);
            squashX_ = 1.0f + 0.4f * k;
            squashY_ = 1.0f - 0.35f * k;
            particles_.dust(e.pos, static_cast<int>(4 + 10 * k), 0.6f + k);
            if (e.strength > tuning::kHardLandingSpeed) addShake(0.35f * k);
            break;
        }
        case EventType::Footstep:
            particles_.dust(e.pos, 1, 0.4f);
            break;
        case EventType::Paint: {
            const auto& b = world.blocks().back();
            const auto& p = pal::kKitenge[b.palette % 5];
            particles_.paintSplash(b.rect.center(), b.rect.w, b.rect.h, p[0], p[1]);
            break;
        }
        case EventType::Chomp: {
            upset_ = 0.6f; // Kato's face falls while the work is eaten
            particles_.crumbs(e.pos, pal::kKitenge[0][0], pal::kKitenge[1][1], 4);
            for (const auto& b : world.blocks())
                if (b.beingEaten) {
                    const auto& p = pal::kKitenge[b.palette % 5];
                    particles_.crumbs(e.pos, p[0], p[1], 3);
                }
            break;
        }
        case EventType::BlockEaten:
            particles_.smoke(e.pos, 1.5f);
            break;
        case EventType::FruitCollected:
            particles_.sparkle(e.pos, pal::kFfene, 14);
            break;
        case EventType::Fed:
            particles_.sparkle(e.pos, pal::kFfene, 10);
            particles_.zed(e.pos + Vec2{10, -20});
            break;
        case EventType::Woke:
            particles_.smoke(e.pos, 2.0f);
            break;
        case EventType::Grew:
            upset_ = 1.4f;
            addShake(0.25f);
            if (world.umbra()) particles_.smoke(world.umbra()->center(), 3.0f);
            break;
        case EventType::Shrunk:
            glad_ = 2.0f;
            particles_.hearts(e.pos + Vec2{0, -40}, 6);
            if (world.umbra()) particles_.sparkle(world.umbra()->center(), rgb(0xE9E2FF), 16);
            break;
        case EventType::Hug:
            particles_.hearts(e.pos + Vec2{-20, -40}, 14);
            glad_ = 3.0f;
            break;
        case EventType::Death:
            addShake(0.8f);
            deathFlash_ = 1.0f;
            particles_.crumbs(e.pos, pal::kKatoSkin, pal::kKatoShade, 18);
            break;
        case EventType::Rescued:
            particles_.sparkle(e.pos, pal::kCream, 22);
            glad_ = 0.6f;
            break;
        case EventType::PlatePressed:
            particles_.dust(e.pos + Vec2{0, 20}, 5, 0.5f);
            break;
        case EventType::Full:
            particles_.smoke(e.pos + Vec2{0, -10}, 1.2f); // a satisfied puff
            break;
        case EventType::Shove:
            upset_ = 0.6f;
            particles_.dust(e.pos, 2, 0.5f); // paint scraping along the ground
            break;
        case EventType::FoodCollected:
            particles_.sparkle(e.pos, rgb(0xD06A86), 12);
            glad_ = 0.8f;
            break;
        case EventType::Shared:
            particles_.hearts(e.pos + Vec2{0, -50}, 8);
            if (e.strength > 0.0f) { // paint shared back: a burst of colour at Kato
                const auto& k = pal::kKitenge[2];
                particles_.paintSplash(world.player().body.box.center(), 40, 40, k[0], k[1]);
            }
            glad_ = 2.0f;
            break;
        case EventType::Greet:
            break; // the speech bubble is drawn from the villager's state
        default:
            break;
        }
    }
}

void WorldRenderer::update(const World& world, float dt) {
    time_ += dt;
    particles_.update(dt);
    shake_ = std::max(0.0f, shake_ - dt * 1.6f);
    deathFlash_ = std::max(0.0f, deathFlash_ - dt * 2.0f);
    upset_ = std::max(0.0f, upset_ - dt);
    glad_ = std::max(0.0f, glad_ - dt);

    // Squash & stretch springs back to 1 with a little wobble (a damped spring).
    const float k = 220.0f;
    const float damping = 16.0f;
    const float accel = -k * (squashX_ - 1.0f) - damping * squashVel_;
    squashVel_ += accel * dt;
    squashX_ += squashVel_ * dt;
    squashY_ = 1.0f / std::max(0.5f, squashX_); // keep the "volume" constant

    // Colour drains out of the world as Umbra grows, and returns as it shrinks.
    const float goal = !world.umbra()                               ? 0.0f
                       : world.umbra()->size() == UmbraSize::Large  ? 1.0f
                       : world.umbra()->size() == UmbraSize::Medium ? 0.45f
                                                                    : 0.1f;
    drain_ = damp(drain_, world.status() == WorldStatus::Won ? 0.0f : goal, 1.8f, dt);

    const Player& p = world.player();
    const float speed = std::fabs(p.body.vel.x);
    runAmount_ = approach(
        runAmount_, p.body.onGround ? clampv(speed / tuning::kRunSpeed, 0.0f, 1.0f) : 0.0f, dt * 6);
    runPhase_ += speed * dt * 0.055f;

    blinkTimer_ -= dt;
    if (blinkTimer_ <= 0.0f) {
        blink_ = 1.0f;
        blinkTimer_ = 2.0f + 3.0f * particles_.rng().next01();
    }
    blink_ = std::max(0.0f, blink_ - dt * 7.0f);

    // Camera: follow Kato with look-ahead in the direction of travel.
    const Level& l = world.level();
    const float halfW = kVirtualWidth * 0.5f / kWorldZoom;
    const float halfH = kVirtualHeight * 0.5f / kWorldZoom;
    const Vec2 kc = p.body.box.center();
    const float look =
        static_cast<float>(p.facing) * 90.0f + clampv(p.body.vel.x * 0.25f, -80.0f, 80.0f);
    Vec2 target{kc.x + look, kc.y - 40.0f};
    target.x = l.widthPx() <= halfW * 2 ? l.widthPx() * 0.5f
                                        : clampv(target.x, halfW, l.widthPx() - halfW);
    target.y = l.heightPx() <= halfH * 2 ? l.heightPx() * 0.5f
                                         : clampv(target.y, halfH, l.heightPx() - halfH);
    lean_ = damp(lean_, static_cast<float>(p.facing) * 12.0f + p.body.vel.x * 0.09f, 1.6f, dt);
    cam_.x = damp(cam_.x, target.x, 3.5f, dt);
    cam_.y = damp(cam_.y, target.y, 3.0f, dt);

    // Ambient life: Umbra's smoke and sleepy z's, dust motes in the air.
    if (const auto& kz = world.umbra()) {
        smokeTimer_ -= dt;
        if (smokeTimer_ <= 0.0f) {
            smokeTimer_ = kz->asleep() ? 0.35f : 0.09f;
            particles_.smoke(kz->center(), kz->scale());
        }
        if (kz->asleep()) {
            zedTimer_ -= dt;
            if (zedTimer_ <= 0.0f) {
                zedTimer_ = 0.8f;
                particles_.zed(kz->center() + Vec2{18, -26});
            }
        }
    }
    moteTimer_ -= dt;
    if (moteTimer_ <= 0.0f) {
        moteTimer_ = 0.25f;
        particles_.motes(cam_, 620.0f);
    }
    if (p.fruit > lastFruit_) lastFruit_ = p.fruit;
}

// -----------------------------------------------------------------------------
//  Drawing
// -----------------------------------------------------------------------------
void WorldRenderer::light(const World& world, float alpha) const {
    const Level& l = world.level();
    solid::Mood m;
    m.drain = drain_ *
              (l.darkFromCol >= 0 ? 0.25f : 0.62f); // colour drains out of the world as Umbra grows
    m.warmth = mood_.warmth * (1.0f - 0.55f * drain_);
    if (l.darkFromCol >= 0) {
        m.darkFrom = static_cast<float>(l.darkFromCol) * kTile;
        const Vec2 kato = lerp(world.player().prevBox, world.player().body.box, alpha).center();
        m.lights.push_back({kato, 260.0f, rgb(0xFFD9A8)});
        for (const auto& b : world.blocks()) { // Kato's paint glows in its own colours
            if (b.barrier) continue;
            const Rect r = b.solidRect();
            m.lights.push_back({r.center(), std::max(r.w, r.h) * 0.6f + 190.0f,
                                mix(pal::kKitenge[b.palette % 5][1], WHITE, 0.2f)});
        }
        for (const auto& f : world.fruits())
            if (!f.collected) m.lights.push_back({f.pos, 170.0f, pal::kFfene});
        for (const auto& f : world.food())
            if (!f.collected) m.lights.push_back({f.pos, 150.0f, rgb(0xF59AB4)});
        for (const auto& h : world.helpers())
            m.lights.push_back({h.foot + Vec2{0, -40}, 230.0f, rgb(0xFFB878)});
        m.lights.push_back({l.friendFoot + Vec2{0, -40}, 330.0f, rgb(0xFFB070)});
        // The shader knows eight lamps: keep the ones closest to Kato.
        std::sort(m.lights.begin(), m.lights.end(),
                  [&](const solid::Light& a, const solid::Light& b) {
                      return distance(a.pos, kato) < distance(b.pos, kato);
                  });
    }
    solid::setMood(m);
}

void WorldRenderer::drawGatesAndPlates(const World& world) const {
    const Level& l = world.level();
    const float open = ease::inOutSine(world.gateOpen());
    const Color wood = rgb(0xA87440);
    for (const auto& g : gates_) {
        if (g.hatch) { // a trapdoor: flaps that swing down out of sight
            const Rect t = Level::tileRect(g.col, g.topRow);
            if (open < 0.97f)
                solid::box({t.center().x, t.y + 8 + open * 30, -40},
                           {t.w - 1, 15 * (1 - open) + 1, 190}, wood);
            continue;
        }
        const float h = static_cast<float>(g.rows) * kTile * (1.0f - open);
        if (h < 1.0f) continue;
        const float x = (static_cast<float>(g.col) + 0.5f) * kTile;
        const float y = static_cast<float>(g.topRow) * kTile;
        for (int k = 0; k < 7; ++k) { // a fence of sharpened poles, across the tunnel
            const float z = -128.0f + 29.0f * static_cast<float>(k);
            const Color c = k % 2 ? wood : rgb(0x8E5E30);
            solid::rod({x, y, z}, {x, y + h - 10, z}, 10.5f, c);
            solid::cone({x, y + h - 10, z}, {x, y + h + 8, z}, 10.5f, c);
        }
        for (float ry = y + h - 34; ry > y + 6; ry -= 64) // rope
            solid::box({x, ry, -40}, {27, 7, 200}, rgb(0xD8B36A));
    }
    for (int r = 0; r < l.rows; ++r)
        for (int c = 0; c < l.cols; ++c) {
            const bool heavy = l.at(c, r) == TileType::HeavyPlate;
            if (l.at(c, r) != TileType::Plate && !heavy) continue;
            const Rect t = Level::tileRect(c, r);
            const bool on = world.platePressed();
            const float down = on ? (heavy ? 12.0f : 7.0f) : 0.0f;
            const float x = t.center().x;
            solid::box({x, t.bottom() - 2, 0}, {t.w - 2, 5, 92}, rgb(0x4A3428));
            const Color slab = on ? pal::kGood : (heavy ? rgb(0x9AA0AA) : rgb(0xE39A4A));
            solid::box({x, t.bottom() - (heavy ? 17.0f : 11.0f) + down, 0},
                       {t.w - (heavy ? 2.0f : 8.0f), heavy ? 15.0f : 8.0f, 84}, slab,
                       on ? 0.5f : 0.1f);
        }
}

void WorldRenderer::drawPlatforms(const World& world, float alpha) const {
    for (const auto& p : world.platforms()) {
        const Rect r = lerp(p.prevRect, p.rect, alpha);
        solid::box({r.center().x, r.y + r.h * 0.5f, 0}, {r.w, r.h, 104}, rgb(0xB37E46));
        solid::box({r.center().x, r.y + 2, 0}, {r.w + 3, 5, 108}, rgb(0xCF9A5C));
        for (int i = 0; i < 2; ++i)
            solid::patternBox({r.center().x, r.y + r.h * 0.55f, i ? 54.0f : -54.0f},
                              {r.w, r.h * 0.7f, 3}, art_.kitenge(1, 1), WHITE);
        for (const float x : {r.x + 12, r.right() - 12}) // ropes up into the dark
            for (const float z : {-44.0f, 44.0f})
                solid::rod({x, r.y, z}, {x, r.y - 620, z}, 1.8f, rgb(0xD8B36A));
    }
}

void WorldRenderer::drawBlocks(const World& world) const {
    const auto& kz = world.umbra();
    for (const auto& b : world.blocks()) {
        Rect s = b.solidRect();
        if (b.barrier) {
            scenery::brambles(b.rect, s, time_,
                              b.beingEaten ? std::sin(time_ * 45.0f) * 1.5f : 0.0f);
            continue;
        }
        if (s.w < 1.0f) continue;
        // Pop in with a little overshoot when freshly painted.
        const float pop = ease::outBack(clampv(b.age / 0.25f, 0.0f, 1.0f));
        const float shiver = b.beingEaten ? std::sin(time_ * 45.0f) * 1.5f : 0.0f;
        const bool hunted = kz && kz->targetBlockId() == b.id && kz->state() == UmbraState::Hunt;
        const float pulse = hunted ? 0.5f + 0.5f * std::sin(time_ * 18) : 0.0f;
        const Vec2 c = s.center();
        solid::patternBox({c.x + shiver, c.y, 0}, {s.w * pop, s.h * pop, 88 * pop},
                          art_.kitenge(b.pattern, b.palette), mix(WHITE, rgb(0xFF8A6A), pulse),
                          0.30f + 0.3f * pulse);
        if (b.eaten > 0.0f) { // bite marks along the eaten edge
            const float ex = b.eatFromLeft ? s.left() : s.right();
            for (int i = 0; i < 6; ++i)
                solid::ball({ex + shiver, s.y + s.h * hash01(i, b.id, 1),
                             -36.0f + 15.0f * static_cast<float>(i)},
                            {7, 7, 9}, pal::kShadow);
        }
        // Fresh paint shows how long until Umbra notices it.
        if (kz && b.age < kz->build().huntDelay && !kz->asleep() && !kz->isSmall()) {
            const float f = 1.0f - b.age / kz->build().huntDelay;
            rlPushMatrix();
            rlTranslatef(0, 0, 50);
            DrawRing({s.right() - 12, s.y - 14}, 6.0f, 10.0f, -90, -90 + 360 * f, 20, WHITE);
            rlPopMatrix();
        }
    }
}

void WorldRenderer::drawCharacters(const World& world, float alpha) const {
    const Player& p = world.player();
    const Rect kbox = lerp(p.prevBox, p.body.box, alpha);
    const Vec2 kfoot = kbox.bottomCenter();
    const bool won = world.status() == WorldStatus::Won;
    const float hugT = won ? clampv(world.statusTime() / 0.4f, 0.0f, 1.0f) : 0.0f;

    // Friends (goal + helpers) and the village face Kato and wave when Kato is near.
    const auto drawPal = [&](Vec2 foot, Friend who, float hugAmount, float cheer) {
        CritterPose pose;
        pose.facing = kfoot.x < foot.x ? -1.0f : 1.0f;
        const float near = clampv(1.0f - std::fabs(kfoot.x - foot.x) / (4 * kTile), 0.0f, 1.0f);
        pose.hug = std::max(hugAmount, near * (0.35f + 0.25f * std::sin(time_ * 6.0f)));
        pose.squashY = 1.0f + 0.03f * std::sin(time_ * 2.0f);
        pose.squashX = 1.0f / pose.squashY;
        pose.blink = std::fmod(time_ + foot.x * 0.01f, 3.7f) < 0.12f ? 1.0f : 0.0f;
        pose.expression = (hugAmount > 0.0f || cheer > 0.0f || near > 0.5f) ? Expression::Happy
                                                                            : Expression::Neutral;
        // A little hop of joy when thanked.
        const float hop = cheer > 0.0f ? std::fabs(std::sin(cheer * 7.0f)) * 10.0f : 0.0f;
        solid::shadow(foot, 30, 0.45f);
        Art::drawFriend({foot.x, foot.y - hop}, who, pose, time_);
        return near;
    };
    const Level& l = world.level();
    for (const auto& h : world.helpers()) {
        const bool listens = h.visit == Visit::Listens;
        const float near = drawPal(h.foot, friendFromName(h.name.c_str()),
                                   listens && h.hugTime > 0 ? 1.0f : 0.0f, 0.0f);
        const float show = h.hugTime > 0 ? 1.0f : clampv(near * 1.8f - 0.2f, 0.0f, 1.0f);
        bubbles_.push_back({{h.foot.x, h.foot.y - 74},
                            listens ? Bubble::Listens : Bubble::Presses,
                            show,
                            time_ + h.foot.x});
    }
    // The village: each one "says" what they would like, in a picture bubble.
    for (const auto& m : world.villagers()) {
        const float near = drawPal(m.foot, friendFromName(m.name.c_str()), 0.0f, m.cheer);
        Bubble what = Bubble::Hello;
        if (m.fed)
            what = Bubble::Thanks;
        else if (l.shareInk > 0.0f)
            what = Bubble::Trade;
        else if (p.food > 0 || !world.food().empty())
            what = Bubble::WantsFood;
        const float show = m.cheer > 0.0f ? 1.0f : clampv(near * 1.8f - 0.2f, 0.0f, 1.0f);
        bubbles_.push_back({{m.foot.x, m.foot.y - 92}, what, show, time_ + m.foot.x});
    }
    drawPal(l.friendFoot, friendFromName(l.friendName.c_str()), hugT, 0.0f);
    if (!won && !world.hasEnoughFood()) { // the exit asks for food, in a picture
        const float near = std::fabs(kfoot.x - l.friendFoot.x) / (5 * kTile);
        bubbles_.push_back({{l.friendFoot.x, l.friendFoot.y - 74},
                            Bubble::NeedFood,
                            clampv(1.5f - near, 0.0f, 1.0f),
                            time_});
    }

    // Food for the village
    for (const auto& f : world.food())
        if (!f.collected) Art::drawTuber(f.pos, time_ + f.pos.x * 0.013f);

    // Fruit
    for (const auto& f : world.fruits())
        if (!f.collected) Art::drawFfene(f.pos, time_ + f.pos.x * 0.01f);

    // Umbra and its tether
    if (const auto& kz = world.umbra()) {
        const Vec2 kc = lerp(kz->prevCenter(), kz->center(), alpha);
        if (!kz->asleep())
            Art::drawTether(
                {kbox.center().x - static_cast<float>(p.facing) * 10.0f, kbox.center().y - 4}, kc,
                time_, kz->isSmall() ? 0.5f : 1.0f);
        UmbraPose kp;
        kp.scale = kz->scale(); // its size is a rule of the game now, not only a mood
        kp.mood = static_cast<int>(kz->state()); // the enum order matches UmbraPose::mood
        kp.full = kz->full();
        kp.lookX = clampv((kbox.center().x - kc.x) / 80.0f, -1.0f, 1.0f);
        kp.chew = std::fabs(std::sin(time_ * 14.0f));
        kp.sleepFraction = kz->sleepFractionLeft();
        if (kz->asleep()) solid::shadow({kc.x, kz->body().box.bottom()}, 44 * kz->scale(), 0.5f);
        Art::drawUmbra(kc, kp, time_);
    }

    // Kato
    if (world.status() == WorldStatus::Dead && world.statusTime() > 0.15f)
        return; // burst into crumbs
    CritterPose pose;
    pose.facing = won ? (l.friendFoot.x >= kfoot.x ? 1.0f : -1.0f) : static_cast<float>(p.facing);
    pose.runAmount = runAmount_;
    pose.runPhase = runPhase_;
    pose.airborne = !p.body.onGround;
    pose.blink = blink_;
    pose.hug = hugT;
    pose.lean = clampv(p.body.vel.x / tuning::kRunSpeed, -1.0f, 1.0f) * 0.07f *
                (p.body.onGround ? 1.0f : 0.4f);
    float sx = squashX_;
    float sy = squashY_;
    if (!p.body.onGround) { // stretch with vertical speed while flying
        const float st = clampv(std::fabs(p.body.vel.y) / 1200.0f, 0.0f, 0.18f);
        sx *= 1.0f - st;
        sy *= 1.0f + st;
    }
    pose.squashX = sx;
    pose.squashY = sy;
    // Kato's face: what is happening right now matters most, then the
    // chapter's mood (heavy chapters leave Kato looking a little low).
    if (won || glad_ > 0.0f)
        pose.expression = Expression::Happy;
    else if (world.status() == WorldStatus::Dead)
        pose.expression = Expression::Surprised;
    else if (upset_ > 0.0f)
        pose.expression = Expression::Sad;
    else if (paintMode_)
        pose.expression = Expression::Determined;
    else if (mood_.warmth < 0.5f && runAmount_ < 0.2f)
        pose.expression = Expression::Sad;
    if (l.hasPaint()) {
        const int nextPalette = static_cast<int>(world.blocks().size() + 1) * 7 % 5;
        pose.brush = pal::kKitenge[nextPalette][0];
    }
    if (p.body.onGround) solid::shadow(kfoot, 27 * sx, 0.5f);
    Art::drawKato(kfoot, pose, time_);
}

void WorldRenderer::drawPaintHelp(const World& world, float alpha,
                                  const std::optional<PaintPreview>& preview) const {
    if (paintMode_ || preview) { // how far the brush reaches
        const Vec2 kc = lerp(world.player().prevBox, world.player().body.box, alpha).center();
        for (int i = 0; i < 40; ++i) {
            const float a = static_cast<float>(i) / 40.0f * kTau + time_ * 0.1f;
            solid::ball({kc.x + std::cos(a) * tuning::kPaintReach,
                         kc.y + std::sin(a) * tuning::kPaintReach, 0},
                        {2.6f, 2.6f, 2.6f}, pal::kCream, 1.0f);
        }
    }
    if (!preview) return;
    const Rect r = preview->rect;
    const Color c = preview->valid ? pal::kGood : pal::kBad;
    const float z = 44.0f;
    for (const float d : {-z, z}) { // a glowing wire box, the size of what you would paint
        solid::rod({r.x, r.y, d}, {r.right(), r.y, d}, 1.8f, c, 1.0f);
        solid::rod({r.x, r.bottom(), d}, {r.right(), r.bottom(), d}, 1.8f, c, 1.0f);
        solid::rod({r.x, r.y, d}, {r.x, r.bottom(), d}, 1.8f, c, 1.0f);
        solid::rod({r.right(), r.y, d}, {r.right(), r.bottom(), d}, 1.8f, c, 1.0f);
    }
    for (const float x : {r.x, r.right()})
        for (const float y : {r.y, r.bottom()})
            solid::rod({x, y, -z}, {x, y, z}, 1.8f, c, 1.0f);
    solid::box({r.center().x, r.center().y, 0}, {r.w, r.h, 2 * z}, fade(c, 0.28f), 1.0f);
}

void WorldRenderer::draw(const World& world, float alpha, const Letterbox& lb,
                         const std::optional<PaintPreview>& preview, bool paintMode) {
    paintMode_ = paintMode;
    bubbles_.clear();
    light(world, alpha);
    const Rect canvas{0, 0, kVirtualWidth, kVirtualHeight};
    Camera2D ui{};
    ui.offset = {lb.offset.x, lb.offset.y};
    ui.zoom = lb.scale;
    BeginMode2D(ui);
    if (outdoors_)
        scenery::sky(canvas, false, drain_ * 0.8f);
    else
        DrawRectangleRec(rr(canvas), rgb(0x1A0E0C));
    EndMode2D();
    {
        const solid::WorldView looking(view(), lb);
        const Level& l = world.level();
        const float floor = (static_cast<float>(l.rows) - 3.0f) * kTile;
        if (outdoors_) {
            scenery::hills(cam_.x, floor, time_, false);
            for (int i = -2; i * 420 < static_cast<int>(l.widthPx()) + 900;
                 ++i) // a matooke garden behind
                scenery::matooke({static_cast<float>(i) * 420.0f + 160.0f * hash01(i, 71), floor,
                                  -260.0f - 150.0f * hash01(i, 72)},
                                 210.0f + 90.0f * hash01(i, 73), i + 8);
            scenery::ground(-1200, l.widthPx() + 1200, floor, kBack - 4);
        }
        solid::draw(level_, WHITE, 0.0f, &art_.soilNoise());
        drawGatesAndPlates(world);
        drawPlatforms(world, alpha);
        drawBlocks(world);
        drawCharacters(world, alpha);
        drawPaintHelp(world, alpha, preview);
        rlDrawRenderBatchActive();
        rlDisableDepthMask(); // dust and sparks must not hide each other
        rlPushMatrix();
        rlTranslatef(0, 0, 46);
        particles_.draw(&ui_);
        rlPopMatrix();
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }
    BeginMode2D(ui);
    const Texture2D& v = art_.vignette();
    DrawTexturePro(v, {0, 0, static_cast<float>(v.width), static_cast<float>(v.height)}, rr(canvas),
                   {0, 0}, 0, fade(WHITE, outdoors_ ? 0.45f : 0.9f));
    // Speech bubbles are drawn flat on top, where their speaker appears on screen.
    solid::setMood({});
    for (const auto& b : bubbles_)
        Art::drawBubble(worldToScreen(b.tail), b.what, b.alpha, b.time);
    if (deathFlash_ > 0.0f) DrawRectangleRec(rr(canvas), fade(rgb(0xC0392B), deathFlash_ * 0.35f));
    EndMode2D();
}

} // namespace lumbra
