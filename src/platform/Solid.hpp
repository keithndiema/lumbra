// =============================================================================
//  platform/Solid.hpp — the 3D kit: lit, solid shapes to build everything from.
//
//  Kato, Umbra, the village and the hills are all made of five shapes: balls,
//  boxes, rods, cones and flat quads. Each call places one, in the same units
//  as the rest of the game (pixels, y down) plus a depth z (towards you = +).
//
//  The same shapes work in two places:
//    * in the WORLD, seen by the perspective camera (see WorldView), and
//    * on the flat menus and hints, like a small model standing on a page.
//
//  BAKING: a pangolin is about seventy shapes. Sending seventy shapes to a cheap
//  phone, sixty times a second, for every animal, is slow. So we build it once
//  into one Model and then draw that. `bake` takes a lambda that draws the
//  shapes, and keeps them instead of showing them.
// =============================================================================
#pragma once

#include "core/Letterbox.hpp"
#include "core/Rect.hpp"
#include "core/View3D.hpp"
#include "platform/RaylibHandles.hpp"

#include <raylib.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace lumbra::solid {

/// A group of shapes joined into one mesh on the graphics card.
using Model = rl::Handle<Mesh, UnloadMesh>;

/// A lamp, a fire or a glowing block. Only matters where the level is dark.
struct Light {
    Vec2 pos;
    float radius = 200.0f;
    Color color = WHITE;
};

/// How the whole picture is lit right now.
struct Mood {
    float drain = 0.0f;    ///< 0 = full colour, 1 = ash grey
    float warmth = 1.0f;   ///< 0 = cold light, 1 = warm
    float darkFrom = 1e9f; ///< to the right of this x it is night
    std::vector<Light> lights;
};

/// Owns the meshes and the lighting shader. Make exactly one, after the window.
class Kit {
public:
    Kit();
    ~Kit();
    Kit(const Kit&) = delete;
    Kit& operator=(const Kit&) = delete;
    struct Impl; ///< defined in Solid.cpp, so nobody else needs to know what is inside

private:
    std::unique_ptr<Impl> impl_;
};

void setMood(const Mood& mood);

// ---- Shapes ------------------------------------------------------------------
// `glow` 0 = lit by the sun like everything else, 1 = shines by itself.
void ball(Vec3 c, Vec3 radii, Color col, float glow = 0.0f);
void box(Vec3 c, Vec3 size, Color col, float glow = 0.0f);
void rod(Vec3 from, Vec3 to, float radius, Color col, float glow = 0.0f);
void cone(Vec3 base, Vec3 tip, float radius, Color col, float glow = 0.0f);
/// A flat oval from `from` to `to`, `width` across: leaves and ears.
void leaf(Vec3 from, Vec3 to, float width, float thick, Color col, float glow = 0.0f);
/// Four corners in order round the edge, facing `normal`.
void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Color col);
/// A box covered in a repeating pattern (64 px per repeat): painted blocks.
void patternBox(Vec3 c, Vec3 size, const Texture2D& pattern, Color tint, float glow = 0.0f);
/// A soft dark spot on the floor under something.
void shadow(Vec2 floor, float radius, float strength, float z = 0.0f);

[[nodiscard]] Model bake(const std::function<void()>& drawShapes);
/// The model called `name`: baked the first time it is asked for, then reused.
const Model& cached(const std::string& name, const std::function<void()>& drawShapes);
/// Start a new model on a flat menu page. It covers the ones drawn before it.
void nextModel();
/// Draw a baked model where the current rlPushMatrix/rlTranslatef say.
/// With a texture, it is multiplied over the model (repeating every 256 px).
void draw(const Model& model, Color tint = WHITE, float glow = 0.0f,
          const Texture2D* texture = nullptr);

/// While this lives, everything is drawn in 3D through `view`, into the part of
/// the canvas given by `frame` (virtual coordinates). RAII, like UiScope.
class WorldView {
public:
    WorldView(const View3D& view, const Letterbox& lb, Rect frame = {0, 0, 1280, 720});
    ~WorldView();
    WorldView(const WorldView&) = delete;
    WorldView& operator=(const WorldView&) = delete;

private:
    Matrix projection_;
    Matrix modelview_;
    int fullWidth_;
    int fullHeight_;
};

/// Call once at the start of each frame: resets the page layers used by models
/// that stand on flat menus.
void newFrame();

} // namespace lumbra::solid
