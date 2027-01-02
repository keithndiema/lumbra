// =============================================================================
//  platform/Scenery.hpp — the outdoors in 3D: hills, sun, clouds, matooke, and
//  the things the village is made of. Shared by the menus, the story and the
//  levels, so that they all look like one place.
//
//  Call these while a solid::WorldView is alive. `floor` is the height (y) of the
//  ground that characters stand on.
// =============================================================================
#pragma once

#include "core/Rect.hpp"
#include "core/View3D.hpp"

#include <raylib.h>

namespace lumbra::scenery {

/// The sky, painted flat behind everything. Call BEFORE the WorldView.
void sky(const Rect& frame, bool sunrise, float drain = 0.0f);
/// Sun, clouds and two rows of round green hills, far behind the action.
void hills(float centerX, float floor, float time, bool sunrise);
/// A strip of ground with grass, from x0 to x1. `front` is how far it comes
/// towards you: in a level it stays behind the play area, so pits stay open.
void ground(float x0, float x1, float floor, float front = 70.0f);
/// A matooke plant standing at `foot`. `seed` varies its leaves.
void matooke(Vec3 foot, float height, int seed);

/// The round food store on its legs; `broken` shows the hole the rain made.
void store(float x, float floor, bool broken, int food, float time);
void basket(Vec3 foot, float size, int food, float time);
void fire(float x, float floor, float time);
/// Grey brambles with ember seeds: only Umbra can eat them.
void brambles(const Rect& whole, const Rect& left, float time, float shiver = 0.0f);

} // namespace lumbra::scenery
