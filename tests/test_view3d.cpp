// tests/test_view3d.cpp — the 3D camera: what you touch is what you paint.
#include "doctest.h"

#include "core/View3D.hpp"

using namespace lumbra;

TEST_CASE("The target is in the middle of the picture") {
    View3D v;
    v.target = {900, 400};
    const Vec2 s = v.toScreen({900, 400, 0});
    CHECK(s.x == doctest::Approx(640));
    CHECK(s.y == doctest::Approx(360));
}

TEST_CASE("toWorld undoes toScreen for every corner of the level in view") {
    View3D v;
    v.target = {1234, 420};
    v.lean = 80;
    for (const float x : {800.0f, 1234.0f, 1700.0f})
        for (const float y : {200.0f, 420.0f, 640.0f}) {
            const Vec2 back = v.toWorld(v.toScreen({x, y, 0}));
            CHECK(back.x == doctest::Approx(x).epsilon(0.001));
            CHECK(back.y == doctest::Approx(y).epsilon(0.001));
        }
}

TEST_CASE("Right is right, down is down, and far things look smaller") {
    View3D v;
    const Vec2 middle = v.toScreen({0, 0, 0});
    CHECK(v.toScreen({100, 0, 0}).x > middle.x);
    CHECK(v.toScreen({0, 100, 0}).y > middle.y);
    const float near = v.toScreen({100, 0, 0}).x - v.toScreen({0, 0, 0}).x;
    const float far = v.toScreen({100, 0, -600}).x - v.toScreen({0, 0, -600}).x;
    CHECK(far < near);
}

TEST_CASE("From a little above, the top of the ground is visible") {
    const View3D v;
    // The far edge of a floor is higher in the picture than its near edge.
    CHECK(v.toScreen({0, 100, -150}).y < v.toScreen({0, 100, 60}).y);
}
