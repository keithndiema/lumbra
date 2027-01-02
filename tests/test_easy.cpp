// tests/test_easy.cpp — easy mode: Umbra is slower, and you can never get stuck.
#include "TestUtil.hpp"

#include "game/SaveData.hpp"
#include "game/Solutions.hpp"
#include "game/Tuning.hpp"

#include <string>

using namespace lumbra;
using namespace lumbra::tuning;
using lumbra::test::stepN;

namespace {
constexpr float T = kTile;

const char* const kPit = R"(name: Pit
ink: 4
---
#                      #
#  U                   #
#                      #
# P                  F #
#######^^^^#############
########################
)";

InputFrame go(float dir) {
    InputFrame in;
    in.moveX = dir;
    return in;
}
bool saw(const World& w, EventType t) {
    for (const auto& e : w.events())
        if (e.type == t) return true;
    return false;
}
} // namespace

TEST_CASE("Easy: falling on thorns takes Kato back to safe ground, and play goes on") {
    World w(test::level(kPit), true);
    bool rescued = false;
    for (int i = 0; i < 60 * 4 && !rescued; ++i) {
        w.step(go(1));
        rescued = saw(w, EventType::Rescued);
    }
    REQUIRE(rescued);
    CHECK(w.status() == WorldStatus::Playing);
    const float x = w.player().body.box.center().x;
    CHECK(x < 7 * T); // before the pit
    CHECK(x > 3 * T); // but not all the way back at the start
    stepN(w, 60);
    CHECK(w.status() == WorldStatus::Playing);
    CHECK(w.player().body.onGround);
}

TEST_CASE("Without easy mode the same fall ends the attempt") {
    World w(test::level(kPit));
    stepN(w, 60 * 4, go(1));
    CHECK(w.status() == WorldStatus::Dead);
}

TEST_CASE("Easy: paint that Umbra eats comes back as ink") {
    for (const bool easy : {false, true}) {
        World w(test::level(kPit), easy);
        InputFrame in;
        in.paint = Rect{4 * T, T, 2 * T, T};
        w.step(in);
        CHECK(w.inkLeft() == doctest::Approx(2.0f));
        stepN(w, 60 * 8);
        REQUIRE(w.blocks().empty());
        CHECK(w.inkLeft() == doctest::Approx(easy ? 4.0f : 2.0f));
    }
}

TEST_CASE("Easy: Umbra notices and eats more slowly") {
    const auto steps = [](bool easy) {
        World w(test::level(kPit), easy);
        InputFrame in;
        in.paint = Rect{4 * T, T, 2 * T, T};
        w.step(in);
        int n = 0;
        while (!w.blocks().empty() && n < 60 * 20) {
            w.step({});
            ++n;
        }
        return n;
    };
    CHECK(steps(true) > steps(false) * 1.4);
}

TEST_CASE("Easy: when Umbra wakes, the jackfruit is there to try again") {
    World w(test::level(test::kFlatLevel), true);
    for (int i = 0; i < 90 && w.player().fruit == 0; ++i)
        w.step(go(1));
    stepN(w, 60);
    InputFrame feed;
    feed.feedPressed = true;
    w.step(feed);
    REQUIRE(w.umbra()->asleep());
    CHECK(w.player().fruit == 0);
    stepN(w, static_cast<int>(60 * (kUmbraSleepTime + 1)));
    CHECK_FALSE(w.umbra()->asleep());
    CHECK(w.player().fruit == 1);
}

TEST_CASE("Easy mode is on for new players, and the choice is saved") {
    SaveData d;
    CHECK(d.easy);
    d.easy = false;
    CHECK_FALSE(SaveData::parse(d.serialize()).easy);
}

TEST_CASE("Every level can also be finished in easy mode") {
    const auto files =
        parseLevelIndex(test::readFile(std::string(LUMBRA_LEVEL_DIR) + "/levels.txt"));
    for (const auto& file : files) {
        CAPTURE(file);
        World w(test::levelFile(file), true);
        script::Autopilot pilot(*script::solutionFor(file));
        for (int f = 0; f < 60 * 90 && w.status() != WorldStatus::Won; ++f)
            w.step(pilot.next(w));
        CHECK(w.status() == WorldStatus::Won);
    }
}
