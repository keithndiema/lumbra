// =============================================================================
//  app/screens/StoryScreen.cpp — the picture-book interludes between acts.
//
//  Each panel is a small 3D stage inside a framed "page", and the camera moves
//  slowly past it. There are no words: the pictures must carry it.
//  Tap (or Space/Enter) turns the page; panels also turn by themselves after
//  a while, so the story keeps a calm, steady pace. "Skip" jumps to the game.
//
//  The story content lives in game/Story.cpp; this file only knows how to
//  PAINT each Scene.
// =============================================================================
#include "app/Options.hpp"
#include "app/screens/Common.hpp"
#include "core/Easing.hpp"
#include "core/MathUtil.hpp"
#include "core/Rng.hpp"
#include "game/Story.hpp"
#include "platform/Art.hpp"
#include "platform/Audio.hpp"
#include "platform/Gfx.hpp"
#include "platform/Input.hpp"
#include "platform/Scenery.hpp"
#include "platform/Solid.hpp"
#include "platform/Ui.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lumbra {

using namespace gfx;
using story::Scene;

namespace {

constexpr float W = 1000.0f; // panel size (local coordinates)
constexpr float H = 470.0f;
constexpr float kFloor = 400.0f;

// ---- The stage -------------------------------------------------------------------
// Each scene is a small 3D stage, 1000 wide. Characters stand at depth 0; what is
// behind them has a negative z. These helpers put things on the stage, so that each
// scene below reads like a stage plan.

/// A slab from the front (z1) to the back (z0), given by its front rectangle.
void slab(Rect r, float z0, float z1, Color c, float glow = 0.0f) {
    solid::box({r.center().x, r.center().y, (z0 + z1) * 0.5f}, {r.w, r.h, z1 - z0}, c, glow);
}

void mood(float warmth, float drain) {
    solid::Mood m;
    m.warmth = warmth;
    m.drain = drain;
    solid::setMood(m);
}

/// Inside the burrow. warmth 0 = a cold grey day, 1 = warm red earth.
void burrow(float warmth, float light) {
    mood(warmth, (1.0f - warmth) * 0.75f);
    const Color tint = mix(rgb(0x6A6A78), WHITE, light * light);
    solid::draw(
        solid::cached(
            "burrow",
            [] {
                slab({-500, -300, 2000, 800}, -260, -230, rgb(0x8A4A30));
                slab({-500, kFloor, 2000, 300}, -240, 170, pal::kSoil);
                slab({-500, kFloor, 2000, 9}, -240, 176, pal::kSoilLight);
                for (int i = 0; i < 60; ++i) // stones in the wall
                    solid::ball({-300 + 1600 * hash01(i, 1), -60 + 440 * hash01(i, 2), -230},
                                {6 + 12 * hash01(i, 3), 5 + 8 * hash01(i, 4), 8},
                                hash01(i, 5) < 0.5f ? rgb(0xA55E3E) : rgb(0x6A3220));
                for (int i = 0; i < 16; ++i) { // roots
                    const float x = -200 + 90.0f * static_cast<float>(i) + 40 * hash01(i, 6);
                    const float z = -200 + 170 * hash01(i, 7);
                    solid::cone({x, -70, z},
                                {x + 20 * (hash01(i, 8) - 0.5f), 30 + 90 * hash01(i, 9), z}, 7,
                                rgb(0x5A3020));
                }
                for (int i = 0; i < 26; ++i) // pebbles on the floor
                    solid::ball(
                        {-100 + 1200 * hash01(i, 11), kFloor - 1, -190 + 330 * hash01(i, 12)},
                        {5 + 5 * hash01(i, 13), 3, 5}, rgb(0xB4684A));
            }),
        tint);
}

/// A soft pool of light on the back wall, or far away.
void glow(const AppContext& ctx, Vec2 c, float r, Color col, float a) {
    const Texture2D& tex = ctx.art.light();
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    rlPushMatrix();
    rlTranslatef(0, 0, -215);
    DrawTexturePro(tex, {0, 0, static_cast<float>(tex.width), static_cast<float>(tex.height)},
                   {c.x - r * 1.25f, c.y - r * 1.25f, r * 2.5f, r * 2.5f}, {0, 0}, 0,
                   fade(col, clampv(a * 0.8f, 0.0f, 1.0f)));
    rlPopMatrix();
    EndBlendMode();
    rlEnableDepthMask();
}

void block(const AppContext& ctx, Rect r, int pattern, int palette, bool glowing, float t,
           float z = 0.0f) {
    const float deep = z < -1.0f ? 14.0f : 84.0f;
    solid::patternBox({r.center().x, r.center().y, z}, {r.w, r.h, deep},
                      ctx.art.kitenge(pattern, palette), WHITE,
                      glowing ? 0.55f + 0.1f * std::sin(t * 3) : 0.25f);
}

CritterPose feeling(float facing, float scale, float t, Expression e) {
    CritterPose p;
    p.facing = facing;
    p.squashX = p.squashY = scale;
    p.blink = std::fmod(t + facing, 3.6f) < 0.12f ? 1.0f : 0.0f;
    p.expression = e;
    return p;
}
void kato(float x, float facing, float scale, float t, Expression e, int brush = -1,
          float floor = kFloor) {
    CritterPose p = feeling(facing, scale, t, e);
    if (brush >= 0) p.brush = pal::kKitenge[brush % 5][0];
    solid::shadow({x, floor}, 30 * scale, 0.5f);
    Art::drawKato({x, floor}, p, t);
}
void friendAt(Friend who, float x, float facing, float scale, float t, Expression e,
              float floor = kFloor) {
    if (floor >= kFloor - 60) solid::shadow({x, kFloor}, 30 * scale, 0.5f);
    Art::drawFriend({x, floor}, who, feeling(facing, scale, t + x, e), t + x);
}
void shadow(Vec2 c, float scale, int state, float t, float lookX = 0.5f) {
    UmbraPose k;
    k.scale = scale;
    k.mood = state;
    k.lookX = lookX;
    k.chew = std::fabs(std::sin(t * 9));
    k.sleepFraction = 0.0f; // no countdown ring in the pictures
    Art::drawUmbra(c, k, t);
}
void tuber(float x, float y, float size, float t) {
    Art::drawTuber({x, y}, t, size);
}
void basket(float x, float y, float size, int food, float t) {
    scenery::basket({x, y, -20}, size, food, t);
}
/// Something painted on a board: standing behind the characters.
void board(Rect r, Color c) {
    slab(r.expanded(8), -96, -84, rgb(0x6A4424));
    slab(r, -90, -80, c, 0.25f);
}
/// Draw what follows further back (towards the wall) or nearer.
class AtDepth {
public:
    explicit AtDepth(float z) {
        rlPushMatrix();
        rlTranslatef(0, 0, z);
    }
    ~AtDepth() { rlPopMatrix(); }
    AtDepth(const AtDepth&) = delete;
    AtDepth& operator=(const AtDepth&) = delete;
};
/// A thought: puffs of cloud around `c`, and a trail of smaller ones to `from`.
void thought(Vec2 c, float w, float h, Vec2 from) {
    const Color col = rgb(0x6A6680);
    for (int i = 0; i < 16; ++i) {
        const float ang = static_cast<float>(i) / 16.0f * kTau;
        solid::ball({c.x + std::cos(ang) * w * 0.42f, c.y + std::sin(ang) * h * 0.36f, -120},
                    {w * 0.15f, h * 0.22f, 26}, col, 0.3f);
    }
    solid::ball({c.x, c.y, -124}, {w * 0.47f, h * 0.44f, 26}, col, 0.3f);
    for (int i = 1; i <= 3; ++i) {
        const Vec2 p = lerp(c + Vec2{0, h * 0.5f}, from, static_cast<float>(i) * 0.27f);
        const float r = 19.0f - 4.0f * static_cast<float>(i);
        solid::ball({p.x, p.y, -60}, {r, r, r}, col, 0.3f);
    }
}
/// Outside, on the hillside.
void hillside(float t, bool sunrise, float drain = 0.0f) {
    mood(1.0f, drain);
    scenery::hills(500, kFloor, t, sunrise);
    scenery::ground(-900, 1900, kFloor);
    const float xs[] = {-150.0f, 40.0f, 985.0f, 1190.0f, 330.0f};
    for (int i = 0; i < 5; ++i)
        scenery::matooke(
            {xs[i], kFloor, i == 4 ? -330.0f : -150.0f - 40.0f * static_cast<float>(i % 2)},
            190.0f + 22.0f * static_cast<float>(i % 3), i);
}
bool isOutside(Scene s) {
    return s == Scene::GatheringFood || s == Scene::StoreRuined || s == Scene::BiggerBaskets ||
           s == Scene::StoreRefilled || s == Scene::SmallBesideUs;
}

// ---- The scenes ------------------------------------------------------------------
void paintScene(const AppContext& ctx, Scene scene, float t) {
    using E = Expression;
    switch (scene) {
    case Scene::GatheringFood: {
        hillside(t, false);
        scenery::store(770, kFloor, false, 12, t);
        for (int i = 0; i < 3; ++i)
            tuber(210 + 62.0f * static_cast<float>(i), kFloor - 16, 1.3f, t);
        kato(440, -1, 1.9f, t, E::Happy);
        basket(540, kFloor, 1.0f, 4, t);
        friendAt(Friend::Mukisa, 630, -1, 1.6f, t, E::Happy);
        break;
    }
    case Scene::TwinsPainting: {
        burrow(1.0f, 1.0f);
        glow(ctx, {500, 220}, 380, pal::kDawn, 0.6f);
        const float grown = clampv(t * 0.5f, 0.15f, 1.0f); // painted... and then it is real
        block(ctx, {430, kFloor - 90, 150 * grown, 90}, 1, 1, true, t);
        block(ctx, {180, 130, 90, 90}, 0, 0, false, t, -215);
        block(ctx, {300, 150, 90, 90}, 2, 3, false, t, -215);
        kato(350, 1, 2.0f, t, E::Happy, 1);
        friendAt(Friend::Nakato, 700, -1, 2.0f, t, E::Surprised);
        break;
    }
    case Scene::StoreRuined: {
        hillside(t, false, 0.6f);
        scenery::store(560, kFloor, true, 0, t);
        solid::ball({500, kFloor - 1, 40}, {230, 2.5f, 70},
                    rgb(0x86B4D0)); // the flood it left behind
        for (int i = 0; i < 4; ++i)
            tuber(410 + 62.0f * static_cast<float>(i), kFloor - 6, 1.1f, t + static_cast<float>(i));
        for (int i = 0; i < 90; ++i) { // rain, at every depth
            const float x = -200 + 1400 * hash01(i, 1);
            const float y = std::fmod(560 * hash01(i, 2) + t * 620, 560.0f) - 140;
            const float z = -300 + 480 * hash01(i, 4);
            solid::rod({x, y, z}, {x - 6, y + 24, z}, 1.1f, rgb(0xCFE4F2), 0.7f);
        }
        kato(250, 1, 1.8f, t, E::Surprised);
        friendAt(Friend::Wanjala, 810, -1, 1.7f, t, E::Sad);
        break;
    }
    case Scene::BiggerBaskets: {
        hillside(t, false);
        const Friend who[] = {Friend::Mukisa, Friend::Apio, Friend::Wanjala};
        for (int i = 0; i < 3; ++i) {
            const float x = 430 + 170.0f * static_cast<float>(i);
            basket(x - 48, kFloor - 6, 1.5f, 0, t);
            friendAt(who[i], x + 30, 1, 1.5f, t, E::Determined);
        }
        basket(150, kFloor, 2.3f, 0, t); // one bigger than Kato
        kato(290, -1, 1.7f, t, E::Surprised);
        break;
    }
    case Scene::SmallestPile: {
        burrow(0.75f, 0.95f);
        glow(ctx, {640, 200}, 330, pal::kDawn, 0.5f);
        const int piles[] = {2, 10, 12, 9};
        for (int i = 0; i < 4; ++i)
            basket(190 + 220.0f * static_cast<float>(i), kFloor, 1.35f, piles[i], t);
        kato(96, 1, 1.7f, t, E::Sad);
        friendAt(Friend::Mukisa, 505, -1, 1.4f, t, E::Happy);
        friendAt(Friend::Apio, 725, -1, 1.4f, t, E::Happy);
        friendAt(Friend::Wanjala, 930, -1, 1.4f, t, E::Neutral);
        break;
    }
    case Scene::Scolded: {
        burrow(0.55f, 0.85f);
        friendAt(Friend::Okello, 330, 1, 2.5f, t, E::Determined);
        for (int i = 0; i < 7; ++i) { // sharp words, without the words
            const float a = -0.75f + 0.25f * static_cast<float>(i);
            const float d = 150 + 14 * std::sin(t * 12 + static_cast<float>(i) * 2);
            solid::cone({400 + std::cos(a) * 110, 270 + std::sin(a) * 110, 30},
                        {400 + std::cos(a) * (d + 34), 270 + std::sin(a) * (d + 34), 30}, 8,
                        pal::kBad, 0.6f);
        }
        CritterPose p = feeling(-1, 1.7f, t, E::Sad);
        p.squashY = 1.4f; // shrinking under it
        Art::drawKato({700, kFloor}, p, t);
        basket(800, kFloor, 0.9f, 1, t);
        break;
    }
    case Scene::SmokeRises: {
        burrow(0.15f, 0.7f);
        glow(ctx, {250, 30}, 260, rgb(0xA8B4D8), 0.5f);
        const float rise = clampv(t * 0.35f, 0.0f, 1.0f);
        shadow({690, 330 - 120 * rise}, 0.8f + 2.0f * rise, 0, t, -0.8f);
        Art::drawTether({440, kFloor - 50}, {680, 350 - 110 * rise}, t, rise);
        kato(400, -1, 1.9f, t, E::Sad);
        break;
    }
    case Scene::HeavyThought: {
        burrow(0.2f, 0.75f);
        thought({610, 165}, 620, 270, {300, 320});
        // In the thought, Kato is a stone, and the friends must carry it.
        solid::ball({610, 118, -60}, {120, 50, 40}, rgb(0x9A98A6));
        {
            const AtDepth inTheThought(-60);
            kato(610, 1, 0.9f, t, E::Sad, -1, 78);
            friendAt(Friend::Mukisa, 520, 1, 1.05f, t, E::Sad, 214);
            friendAt(Friend::Apio, 610, 1, 1.05f, t, E::Sad, 220);
            friendAt(Friend::Nakato, 700, -1, 1.05f, t, E::Sad, 214);
        }
        shadow({130, 235}, 2.4f, 0, t, 0.8f);
        kato(260, 1, 1.9f, t, E::Sad);
        break;
    }
    case Scene::PullingAway: {
        burrow(0.45f, 0.85f);
        glow(ctx, {760, kFloor - 90}, 260, pal::kDawn, 0.8f);
        scenery::fire(760, kFloor, t);
        friendAt(Friend::Mukisa, 640, 1, 1.5f, t, E::Neutral);
        friendAt(Friend::Wanjala, 880, -1, 1.5f, t, E::Neutral);
        friendAt(Friend::Nakato, 540, -1, 1.5f, t, E::Sad); // the one who looks back
        kato(230, -1, 1.7f, t, E::Sad);
        shadow({130, 210}, 2.6f, 0, t, 0.7f);
        break;
    }
    case Scene::CheerUp: {
        burrow(0.45f, 0.9f);
        const float hop = std::fabs(std::sin(t * 4)) * 40;
        for (int i = 0; i < 10; ++i) { // a very bright sun, held far too close
            const float a = static_cast<float>(i) / 10.0f * kTau + t * 0.6f;
            solid::rod({690 + std::cos(a) * 66, 160 + std::sin(a) * 66, -90},
                       {690 + std::cos(a) * 96, 160 + std::sin(a) * 96, -90}, 6, pal::kFfene, 1.0f);
        }
        solid::ball({690, 160, -90}, {52, 52, 52}, pal::kFfene, 0.8f);
        friendAt(Friend::Apio, 690, -1, 1.9f, t, E::Happy, kFloor - hop);
        kato(430, -1, 1.9f, t, E::Sad);
        shadow({230, 220}, 2.3f + 0.5f * clampv(t * 0.4f, 0.0f, 1.0f), 0, t, 0.9f);
        break;
    }
    case Scene::Listening: {
        burrow(0.8f, 0.95f);
        glow(ctx, {530, 330}, 260, pal::kDawn, 0.65f);
        kato(470, 1, 1.9f, t, E::Neutral);
        friendAt(Friend::Mukisa, 600, 1, 1.9f, t, E::Neutral); // side by side, saying nothing
        shadow({250, 330}, 1.9f - 1.1f * clampv(t * 0.35f, 0.0f, 1.0f), 0, t, 0.8f);
        break;
    }
    case Scene::WatchingIt: {
        burrow(0.65f, 0.95f);
        shadow({210, 230 + 6 * std::sin(t * 2)}, 2.0f, 0, t, 0.9f);
        kato(420, 1, 1.9f, t, E::Determined, 2);
        // What Kato has learned, painted on the wall as little pictures.
        board({566, 76, 368, 278}, pal::kCream);
        const AtDepth onTheBoard(-58);
        const auto arrow = [](float x, float y) {
            solid::rod({x, y, 0}, {x + 26, y, 0}, 3.2f, pal::kInk);
            solid::cone({x + 22, y, 0}, {x + 42, y, 0}, 10, pal::kInk);
        };
        block(ctx, {600, 108, 84, 42}, 0, 0, false, t, -2.0f); // paint -> it eats
        arrow(712, 130);
        shadow({830, 134}, 1.0f, 2, t, 0);
        Art::drawFfene({642, 222}, t, 1.6f); // jackfruit -> it sleeps
        arrow(712, 222);
        shadow({830, 222}, 1.0f, 3, t, 0);
        friendAt(Friend::Mukisa, 642, 1, 1.0f, t, E::Neutral, 336); // company -> it shrinks
        arrow(712, 314);
        shadow({830, 316}, 0.5f, 0, t, 0);
        break;
    }
    case Scene::ItEatsTheWay: {
        burrow(0.75f, 0.95f);
        glow(ctx, {900, 260}, 300, pal::kDawn, 0.9f);
        slab({555, -120, 118, 300}, -230, 90, pal::kSoil);
        {
            const float gone = 40 * clampv(t * 0.2f, 0.0f, 1.0f);
            scenery::brambles({568, 180, 94, kFloor - 180},
                              {568 + gone, 180, 94 - gone, kFloor - 180}, t);
        }
        shadow({540, 270}, 2.0f, 2, t, 0.8f);
        kato(300, 1, 1.9f, t, E::Surprised);
        break;
    }
    case Scene::StandingOnIt: {
        burrow(0.8f, 0.95f);
        glow(ctx, {840, 120}, 280, pal::kDawn, 0.8f);
        slab({660, 190, 700, 290}, -230, 110, pal::kSoil);
        slab({658, 188, 704, 11}, -230, 114, pal::kSoilLight);
        tuber(820, 168, 1.5f, t);
        shadow({520, kFloor - 50}, 2.5f, 3, t, 0);
        kato(520, 1, 1.8f, t, E::Determined, -1, kFloor - 92);
        break;
    }
    case Scene::PaintingUmbra: {
        burrow(0.75f, 0.95f);
        glow(ctx, {560, 200}, 320, pal::kDawn, 0.55f);
        board({456, 66, 228, 238}, rgb(0xE8D7B0)); // barkcloth
        {
            const AtDepth onTheCloth(-62);
            shadow({570, 190}, 2.3f, 0, 0.0f, 0); // time 0: a painting holds still
        }
        kato(370, 1, 1.9f, t, E::Determined, 0);
        shadow({170, 260 + 6 * std::sin(t * 2)}, 1.8f, 0, t, 0.9f);
        break;
    }
    case Scene::NakatoSees: {
        burrow(0.85f, 1.0f);
        board({75, 85, 170, 180}, rgb(0xE8D7B0));
        {
            const AtDepth onTheCloth(-62);
            shadow({160, 180}, 1.6f, 0, 0.0f, 0);
        }
        glow(ctx, {560, 300}, 280, pal::kDawn, 0.6f);
        shadow({600, 190 + 6 * std::sin(t * 2)}, 1.7f, 0, t, t > 2 ? 0.8f : -0.4f);
        kato(400, 1, 1.9f, t, E::Neutral);
        friendAt(Friend::Nakato, 780, -1, 1.9f, t, E::Surprised);
        for (int i = 0; i < 3; ++i) // seeing it, for the first time
            solid::rod({735, 285.0f - 15.0f * static_cast<float>(i), 20},
                       {685, 255.0f - 22.0f * static_cast<float>(i), 20}, 2.2f, pal::kCream, 1.0f);
        break;
    }
    case Scene::GoingTogether: {
        burrow(0.9f, 0.95f);
        glow(ctx, {880, 250}, 360, pal::kDawn, 0.9f);
        CritterPose walk = feeling(1, 1.9f, t, E::Determined);
        walk.runAmount = 0.5f;
        walk.runPhase = t * 8;
        Art::drawKato({430, kFloor}, walk, t);
        walk.runPhase += 1.5f;
        Art::drawFriend({600, kFloor}, Friend::Nakato, walk, t);
        shadow({270, 280 + 5 * std::sin(t * 2)}, 1.2f, 0, t, 0.9f);
        break;
    }
    case Scene::StoreRefilled: {
        hillside(t, true);
        scenery::store(700, kFloor, false, 20, t);
        friendAt(Friend::Okello, 860, -1, 1.7f, t, E::Happy);
        friendAt(Friend::Mukisa, 520, 1, 1.5f, t, E::Happy);
        basket(590, kFloor, 1.1f, 8, t);
        friendAt(Friend::Nakato, 400, 1, 1.6f, t, E::Happy);
        kato(270, 1, 1.6f, t, E::Happy);
        shadow({185, 330}, 0.6f, 0, t, 0.8f);
        break;
    }
    case Scene::SmallBesideUs: {
        mood(1.0f, 0.0f);
        scenery::hills(500, kFloor, t, true);
        scenery::ground(-900, 1900, kFloor);
        solid::ball({500, 560, -60}, {900, 250, 260}, rgb(0x6FA84A)); // the top of a hill
        friendAt(Friend::Apio, 150, 1, 1.4f, t, E::Happy, 336);
        friendAt(Friend::Mukisa, 270, 1, 1.4f, t, E::Happy, 322);
        kato(400, 1, 1.6f, t, E::Happy, -1, 312);
        shadow({490, 288 + 3 * std::sin(t * 2)}, 0.55f, 0, t, 0.5f); // small, and still there
        friendAt(Friend::Nakato, 580, 1, 1.6f, t, E::Happy, 312);
        friendAt(Friend::Wanjala, 850, -1, 1.4f, t, E::Happy, 338);
        break;
    }
    }
}

// ---- The screen ---------------------------------------------------------------------
constexpr int kSkip = 1;
constexpr float kAutoTurn = 7.0f; ///< a page turns by itself after this long

class StoryScreen final : public Screen {
public:
    StoryScreen(AppContext& ctx, int interlude) : interlude_(interlude) {
        if (!ctx.audio.generated()) ctx.audio.generate();
        ctx.audio.setMusicDuck(0.75f); // softer music while the story is told
        buttons_.add(kSkip, {1104, 24, 150, 52}, "Skip", Icon::Next, ButtonStyle::Ghost);
        // Remember it was seen (stories play automatically only the first time).
        if (interlude_ >= 0 && interlude_ < 31) {
            ctx.save.storySeen |= 1 << interlude_;
            ctx.persist();
        }
        if (ctx.options.capturing()) autoTurn_ = 4.0f; // screenshots step through quickly
    }

    void update(AppContext& ctx, float dt, bool focused) override {
        t_ += dt;
        pageTime_ += dt;
        if (!focused || leaving_) return;
        const bool next = ctx.input.anyPressed() || ctx.input.keyPressed(KEY_SPACE) ||
                          ctx.input.keyPressed(KEY_ENTER) || ctx.input.keyPressed(KEY_RIGHT);
        if (auto id = buttons_.update(ctx.input, dt, &ctx.audio);
            (id && *id == kSkip) || ctx.input.backPressed()) {
            finish(ctx);
            return;
        }
        if ((next && pageTime_ > 0.8f) || pageTime_ > autoTurn_) turnPage(ctx);
    }

    void draw(AppContext& ctx, float) override {
        UiScope ui(ctx.view);
        DrawRectangleGradientV(0, 0, 1280, 720, rgb(0x1E1218), rgb(0x0E0A0C));
        // Chapter heading
        char buf[64];
        if (interlude_ == story::kEpilogue)
            std::snprintf(buf, sizeof buf, "The end");
        else
            std::snprintf(buf, sizeof buf, "Act %d", interlude_ + 1);
        ctx.ui.text(buf, {640, 22}, 22, fade(pal::kDawn, 0.9f), Align::Center);
        const char* title = interlude_ == story::kEpilogue
                                ? "Not Alone"
                                : story::chapters()[static_cast<std::size_t>(interlude_)].title;
        ctx.ui.text(title, {640, 48}, 34, pal::kCream, Align::Center);

        // The page: fades in, then slowly zooms (Ken Burns).
        const float in = ease::outCubic(clampv(pageTime_ / 0.9f, 0.0f, 1.0f));
        const Rect frame{140, 140, W, H};
        Ui::panel(frame.expanded(14), fade(pal::kCream, in), 18, true);
        const Scene scene = story::panel(interlude_, page_).scene;
        if (isOutside(scene))
            scenery::sky(frame, scene == Scene::StoreRefilled || scene == Scene::SmallBesideUs,
                         scene == Scene::StoreRuined ? 0.8f : 0.0f);
        {
            // A slow move in, and a little to the side: you can feel the depth.
            const float along = clampv(pageTime_ / kAutoTurn, 0.0f, 1.0f);
            View3D v;
            v.target = {W * 0.5f, H * 0.5f};
            v.height = H * (1.04f - 0.07f * along);
            v.lift = 60.0f;
            v.lean = -90.0f + 180.0f * along;
            const solid::WorldView looking(v, ctx.view, frame);
            paintScene(ctx, scene, t_);
        }
        ctx.clip(frame);
        DrawRectangle(0, 0, 1280, 720, fade(rgb(0x0E0A0C), 1.0f - in)); // fade the picture in
        ctx.unclip();

        // Page dots
        const int n = story::panelCount(interlude_);
        for (int i = 0; i < n; ++i)
            DrawCircleV(
                {640 + (static_cast<float>(i) - (static_cast<float>(n) - 1) * 0.5f) * 26, 700},
                i == page_ ? 7.0f : 5.0f, fade(pal::kCream, i == page_ ? 0.9f : 0.35f));
        buttons_.draw(ctx.ui);
    }

private:
    void turnPage(AppContext& ctx) {
        if (page_ + 1 < story::panelCount(interlude_)) {
            ++page_;
            pageTime_ = 0.0f;
            ctx.audio.play(Sfx::Click, 0.5f, 0.8f);
        } else {
            finish(ctx);
        }
    }
    void finish(AppContext& ctx) {
        leaving_ = true;
        ctx.audio.setMusicDuck(1.0f);
        if (interlude_ == story::kEpilogue) {
            ctx.go(Goto{ScreenId::Credits});
        } else {
            const int c = clampv(interlude_, 0, story::kChapterCount - 1);
            ctx.go(Goto{ScreenId::Play, story::chapters()[static_cast<std::size_t>(c)].firstLevel});
        }
    }

    int interlude_;
    int page_ = 0;
    float t_ = 0.0f;
    float pageTime_ = 0.0f;
    float autoTurn_ = kAutoTurn;
    bool leaving_ = false;
    ButtonList buttons_;
};

} // namespace

std::unique_ptr<Screen> makeStoryScreen(AppContext& ctx, int interlude) {
    return std::make_unique<StoryScreen>(ctx, interlude);
}

Command startLevel(const AppContext& ctx, int levelIndex) {
    if (story::startsChapter(levelIndex)) {
        const int c = story::chapterForLevel(levelIndex);
        if ((ctx.save.storySeen & (1 << c)) == 0) return Goto{ScreenId::Story, c};
    }
    return Goto{ScreenId::Play, levelIndex};
}

} // namespace lumbra
