// =============================================================================
//  platform/WorldRenderer.hpp — draws a game::World, beautifully and cheaply.
//
//  The level is a real 3D place, seen through a camera (core/View3D.hpp):
//    1. the sky and far hills, or the back wall of a tunnel
//    2. the ground, the village homes and the plants: baked ONCE into one model
//    3. gates, platforms, painted blocks and everybody who moves
//    4. particles, then the vignette on top
//
//  Reading the World is const-only: the renderer can never change the game.
//  It keeps its own *presentation* state (camera, squash & stretch, blink
//  timers, particles), which is updated from the World's events.
// =============================================================================
#pragma once

#include "core/Letterbox.hpp"
#include "core/Rect.hpp"
#include "core/Vec2.hpp"
#include "core/View3D.hpp"
#include "game/Story.hpp"
#include "game/World.hpp"
#include "platform/Art.hpp"
#include "platform/Particles.hpp"
#include "platform/RaylibHandles.hpp"
#include "platform/Solid.hpp"

#include <raylib.h>

#include <optional>
#include <vector>

namespace lumbra {

class Art;
class Ui;

/// The rectangle being dragged in paint mode (world coordinates).
struct PaintPreview {
    Rect rect;
    bool valid = false;
    float cost = 0.0f;
    const char* reason = "";
};

class WorldRenderer {
public:
    WorldRenderer(const Art& art, const Ui& ui) : art_(art), ui_(ui) {}

    /// Prepare for a (new or restarted) level: bake the ground, snap the camera.
    void setLevel(const World& world);
    /// Kato's emotional "weather" for this chapter (see game/Story.hpp):
    /// it tints the burrow and sets how big Umbra is drawn.
    void setMood(const story::Mood& mood) { mood_ = mood; }
    /// React to one simulation step's events (dust, splashes, shake…).
    void onEvents(const World& world);
    /// Advance presentation state by one fixed step.
    void update(const World& world, float dt);
    /// Draw everything. `alpha` interpolates between the last two sim steps.
    /// `lb` maps the virtual 1280x720 canvas onto the physical screen.
    void draw(const World& world, float alpha, const Letterbox& lb,
              const std::optional<PaintPreview>& preview, bool paintMode);

    [[nodiscard]] Vec2 screenToWorld(Vec2 virt) const;
    [[nodiscard]] Vec2 worldToScreen(Vec2 world) const;
    void addShake(float amount);
    Particles& particles() { return particles_; }

private:
    void bakeLevel(const World& world);
    void light(const World& world, float alpha) const;
    void drawGatesAndPlates(const World& world) const;
    void drawPlatforms(const World& world, float alpha) const;
    void drawBlocks(const World& world) const;
    void drawCharacters(const World& world, float alpha) const;
    void drawPaintHelp(const World& world, float alpha,
                       const std::optional<PaintPreview>& preview) const;
    [[nodiscard]] View3D view() const;

    const Art& art_;
    const Ui& ui_;
    Particles particles_;
    solid::Model level_;   ///< ground, homes and plants, as one mesh
    bool outdoors_ = true; ///< open to the sky, or inside a tunnel
    struct GateColumn {
        int col;
        int topRow;
        int rows;
        bool hatch = false; ///< part of a horizontal trapdoor in the floor
    };
    std::vector<GateColumn> gates_;
    struct Saying {
        Vec2 tail;
        Bubble what;
        float alpha;
        float time;
    };
    mutable std::vector<Saying> bubbles_; ///< filled while drawing characters, shown last

    // Presentation state
    Vec2 cam_{640, 360};
    float lean_ = 0.0f; ///< the camera drifts to the side Kato runs to
    float shake_ = 0.0f;
    float time_ = 0.0f;
    float squashX_ = 1.0f;
    float squashY_ = 1.0f;
    float squashVel_ = 0.0f;
    float runPhase_ = 0.0f;
    float runAmount_ = 0.0f;
    float blinkTimer_ = 2.0f;
    float blink_ = 0.0f;
    float smokeTimer_ = 0.0f;
    float zedTimer_ = 0.0f;
    float moteTimer_ = 0.0f;
    float deathFlash_ = 0.0f;
    float drain_ = 0.0f; ///< 0 = full colour, 1 = ash grey (follows Umbra's size)
    float upset_ = 0.0f; ///< > 0 while Kato watches the work being eaten or pushed
    float glad_ = 0.0f;  ///< > 0 after something kind happens
    bool paintMode_ = false;
    story::Mood mood_{};
    int lastFruit_ = 0;
};

} // namespace lumbra
