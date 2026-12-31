// Exercises. These are skipped until you write the code they test. To run one:
//     tests --no-skip -tc="Exercise 2*"
// When it passes, delete `* doctest::skip()` so that it runs every time.
#include "helpers.hpp"

TEST_CASE("Exercise 2: damage falls off with distance" * doctest::skip()) {
    WeaponDef def;
    def.falloffStart = 10;
    def.falloffEnd = 30;
    def.falloffMinimum = 0.5f;
    CHECK(falloffMultiplier(def, 0) == Approx(1));
    CHECK(falloffMultiplier(def, 10) == Approx(1));
    CHECK(falloffMultiplier(def, 20) == Approx(0.75f));
    CHECK(falloffMultiplier(def, 30) == Approx(0.5f));
    CHECK(falloffMultiplier(def, 500) == Approx(0.5f));

    def.falloffEnd = def.falloffStart;  // must not divide by zero
    CHECK(falloffMultiplier(def, 5) == Approx(1));
    CHECK(falloffMultiplier(def, 10) >= 0.5f);
    CHECK(falloffMultiplier(def, 11) == Approx(0.5f));
}

TEST_CASE("Exercise 3: bots find cover" * doctest::skip()) {
    const Vec3 threatEye{0, 1.65f, -20};
    auto solids = makeDuelField();
    CHECK_FALSE(findCover(solids, {0, 0, 0}, threatEye, 20));  // nowhere to hide

    solids.push_back(boxAt({8, 0, 0}, 3, 1.0f, 1));  // nearest, but too low
    solids.push_back(boxAt({-6, 0, 4}, 4, 3, 1));    // good
    solids.push_back(boxAt({14, 0, 0}, 4, 3, 1));    // good but further
    const auto spot = findCover(solids, {0, 0, 0}, threatEye, 20);
    REQUIRE(spot);
    CHECK(spot->y == Approx(0));
    CHECK(length(*spot) <= 20);
    CHECK(spot->x < 0);
    CHECK_FALSE(lineOfSight(solids, threatEye, *spot + Vec3{0, 1.65f, 0}));
    CHECK_FALSE(lineOfSight(solids, threatEye, *spot + Vec3{0, 1.0f, 0}));
    const Box body = boxAt(*spot + Vec3{0, 0.01f, 0}, 0.8f, 1.8f, 0.8f);
    for (const Box& s : solids) CHECK_FALSE(overlaps(body, s));

    CHECK_FALSE(findCover(solids, {0, 0, 0}, threatEye, 2));  // all out of reach
}
