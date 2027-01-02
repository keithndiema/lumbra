// =============================================================================
//  app/screens/Common.hpp — shared pieces for the menu screens, and the
//  factory functions that build each screen.
// =============================================================================
#pragma once

#include "app/Screen.hpp"
#include "core/Vec2.hpp"
#include "core/View3D.hpp"

#include <memory>

namespace lumbra {

// ---- Screen factories (one per screen file) ------------------------------------
std::unique_ptr<Screen> makeSplashScreen(AppContext& ctx);
std::unique_ptr<Screen> makeTitleScreen(AppContext& ctx);
std::unique_ptr<Screen> makeLevelSelectScreen(AppContext& ctx);
std::unique_ptr<Screen> makePlayScreen(AppContext& ctx, int levelIndex);
std::unique_ptr<Screen> makePauseScreen(AppContext& ctx);
std::unique_ptr<Screen> makeSettingsScreen(AppContext& ctx);
std::unique_ptr<Screen> makeLevelCompleteScreen(AppContext& ctx);
std::unique_ptr<Screen> makeCreditsScreen(AppContext& ctx);
std::unique_ptr<Screen> makeAboutScreen(AppContext& ctx);
std::unique_ptr<Screen> makeStoryScreen(AppContext& ctx, int interlude);

/// Where to go when the player starts a level: its chapter's story first (once),
/// otherwise straight into play.
Command startLevel(const AppContext& ctx, int levelIndex);

// ---- Shared drawing -------------------------------------------------------------
/// The village hillside at dawn in 3D, used by every menu.
/// `scroll` walks past it (the title scene walks to the right).
void drawMenuBackdrop(const AppContext& ctx, float time, float scroll);
/// The camera of that backdrop, for screens that put a character into it.
View3D menuView();
/// The big "Lumbra" logo with its subtitle.
void drawLogo(const AppContext& ctx, Vec2 center, float scale, float time);
/// Dim everything behind an overlay.
void dimBackground(float amount);

} // namespace lumbra
