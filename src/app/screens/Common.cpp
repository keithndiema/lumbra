// =============================================================================
//  app/screens/Common.cpp — pieces that several screens share: the factory that
//  makes a screen from its id, the logo and the dawn backdrop.
//
//  A FACTORY is a function that decides which class to create. Read after
//  Screen.hpp (stop 14).
// =============================================================================
#include "app/screens/Common.hpp"

#include "core/MathUtil.hpp"
#include "core/Rng.hpp"
#include "platform/Art.hpp"
#include "platform/Gfx.hpp"
#include "platform/Scenery.hpp"
#include "platform/Solid.hpp"
#include "platform/Ui.hpp"

#include <cmath>
#include <string>

namespace lumbra {

using namespace gfx;

std::unique_ptr<Screen> makeScreen(ScreenId id, int arg, AppContext& ctx) {
    switch (id) {
    case ScreenId::Splash:
        return makeSplashScreen(ctx);
    case ScreenId::Title:
        return makeTitleScreen(ctx);
    case ScreenId::LevelSelect:
        return makeLevelSelectScreen(ctx);
    case ScreenId::Play:
        return makePlayScreen(ctx, arg);
    case ScreenId::Pause:
        return makePauseScreen(ctx);
    case ScreenId::Settings:
        return makeSettingsScreen(ctx);
    case ScreenId::LevelComplete:
        return makeLevelCompleteScreen(ctx);
    case ScreenId::Credits:
        return makeCreditsScreen(ctx);
    case ScreenId::Story:
        return makeStoryScreen(ctx, arg);
    case ScreenId::About:
        return makeAboutScreen(ctx);
    }
    return makeTitleScreen(ctx);
}

void dimBackground(float amount) {
    DrawRectangle(-10, -10, 1300, 740, fade(pal::kNight, amount));
}

View3D menuView() {
    View3D v;
    v.target = {640, 360};
    v.height = 720;
    v.lift = 150;
    return v;
}

void drawMenuBackdrop(const AppContext& ctx, float time, float scroll) {
    // The village hillside at dawn, going by. The ground is at y = 600.
    constexpr float kGround = 600.0f;
    scenery::sky({0, 0, 1280, 720}, true);
    solid::setMood({});
    const solid::WorldView looking(menuView(), ctx.view);
    scenery::hills(640, kGround, time, true);
    scenery::ground(-1200, 2500, kGround);
    const float span = 2900.0f;
    const auto pass = [&](float start) { // walk past, then come round again
        const float x = std::fmod(start - scroll, span);
        return (x < 0 ? x + span : x) - 800.0f;
    };
    for (int i = 0; i < 9; ++i)
        scenery::matooke({pass(static_cast<float>(i) * 322.0f + 90 * hash01(i, 1)), kGround,
                          -190.0f - 190.0f * hash01(i, 2)},
                         230.0f + 110.0f * hash01(i, 3), i);
    for (int i = 0; i < 2; ++i) {
        rlPushMatrix();
        rlTranslatef(pass(600.0f + 1450.0f * static_cast<float>(i)), kGround, -130);
        solid::draw(solid::cached("menu home" + std::to_string(i),
                                  [&] { Art::villageHome({0, 0, 0}, i); }));
        rlPopMatrix();
    }
    for (int i = 0; i < 60; ++i) { // grass by the path
        const float x = pass(span * hash01(i, 5));
        const float z = i % 2 ? 50.0f + 70.0f * hash01(i, 6) : -60.0f - 80.0f * hash01(i, 7);
        solid::cone(
            {x, kGround, z},
            {x + 3 * std::sin(time + static_cast<float>(i)), kGround - 14 - 14 * hash01(i, 8), z},
            3.4f, i % 3 ? rgb(0x5E9A34) : rgb(0x8CC257));
    }
}

void drawLogo(const AppContext& ctx, Vec2 c, float scale, float time) {
    const float bob = std::sin(time * 1.6f) * 4.0f;
    const float size = 150.0f * scale;
    ctx.ui.text("Lumbra", {c.x + 5, c.y + 8 + bob}, size, fade(pal::kNight, 0.55f), Align::Center);
    ctx.ui.text("Lumbra", {c.x, c.y + bob}, size, pal::kCream, Align::Center);
    Ui::kitengeBand({c.x - 170 * scale, c.y + size * 0.98f + bob, 340 * scale, 16 * scale}, 0,
                    time);
    ctx.ui.text("paint your way through", {c.x, c.y + size * 1.12f + bob}, 30 * scale, pal::kCream,
                Align::Center, true);
}

} // namespace lumbra
