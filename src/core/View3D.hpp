// =============================================================================
//  core/View3D.hpp — the 3D camera, as plain maths.
//
//  The rules of the game stay flat: Kato only ever moves left, right, up and
//  down. The PICTURE is 3D. The level stands at depth z = 0, things behind it
//  have a negative z and things in front a positive one, and this camera looks
//  at it from in front and a little above.
//
//  Two questions go through here:
//    * toScreen: where on the screen does a point in the world appear?
//    * toWorld:  which point of the level is under this finger? (painting)
//  They undo each other, and tests/test_view3d.cpp checks exactly that.
//
//  As everywhere in Lumbra, y grows DOWNWARDS.
// =============================================================================
#pragma once

#include "core/Letterbox.hpp"
#include "core/Vec2.hpp"

#include <cmath>

namespace lumbra {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    [[nodiscard]] constexpr float dot(Vec3 o) const { return x * o.x + y * o.y + z * o.z; }
    [[nodiscard]] float length() const { return std::sqrt(dot(*this)); }
    [[nodiscard]] Vec3 normalized() const {
        const float l = length();
        return l > 1e-6f ? *this * (1.0f / l) : Vec3{};
    }
};

/// The cross product: a direction at right angles to both a and b.
constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct View3D {
    Vec2 target{};               ///< the point of the level in the middle of the picture
    float height = 626.0f;       ///< how much of the level fits from top to bottom (pixels)
    float lift = 190.0f;         ///< how far above the target the camera floats
    float lean = 0.0f;           ///< how far to the side it floats (gives parallax)
    float tanHalfFov = 0.3f;     ///< the lens: small = far away and flat, large = close and deep
    float width = kVirtualWidth; ///< the picture's size on the virtual canvas
    float tall = kVirtualHeight;

    [[nodiscard]] float distance() const { return height * 0.5f / tanHalfFov; }
    [[nodiscard]] Vec3 eye() const { return {target.x + lean, target.y - lift, distance()}; }
    /// The camera's own directions: into the picture, to its right, to its bottom.
    [[nodiscard]] Vec3 forward() const {
        return (Vec3{target.x, target.y, 0.0f} - eye()).normalized();
    }
    [[nodiscard]] Vec3 right() const {
        const Vec3 f = forward();
        return Vec3{-f.z, 0.0f, f.x}.normalized();
    }
    [[nodiscard]] Vec3 down() const { return cross(right(), forward()); }

    /// A point in the world -> a point in the picture (0..width, 0..tall).
    [[nodiscard]] Vec2 toScreen(Vec3 p) const {
        const Vec3 d = p - eye();
        const float depth = d.dot(forward());
        if (depth < 1.0f) return {-9999.0f, -9999.0f}; // behind the camera
        const float perPixel = tall * 0.5f / (depth * tanHalfFov);
        return {width * 0.5f + d.dot(right()) * perPixel, tall * 0.5f + d.dot(down()) * perPixel};
    }
    /// A point in the picture -> the point of the level (z = 0) behind it.
    /// Shoot a ray from the eye through that pixel, and see where it lands.
    [[nodiscard]] Vec2 toWorld(Vec2 s) const {
        const float u = (s.x - width * 0.5f) / (tall * 0.5f) * tanHalfFov;
        const float v = (s.y - tall * 0.5f) / (tall * 0.5f) * tanHalfFov;
        const Vec3 ray = forward() + right() * u + down() * v;
        const Vec3 from = eye();
        const float t = ray.z < -1e-4f ? -from.z / ray.z : 0.0f;
        return {from.x + ray.x * t, from.y + ray.y * t};
    }
};

} // namespace lumbra
