#include "doctest/doctest.h"
#include "math/aabb.h"

TEST_CASE("AABB: negative size")
{
    CHECK(AABB({0, 0, 0}, {-1, 1, 1}).is_same(AABB({0, 0, 0}, {1, 1, 1})));
    CHECK(AABB({0, 0, 0}, {1, -1, 1}).is_same(AABB({0, 0, 0}, {1, 1, 1})));
    CHECK(AABB({0, 0, 0}, {1, 1, -1}).is_same(AABB({0, 0, 0}, {1, 1, 1})));
    CHECK(AABB({0, 0, 0}, {-1, -1, -1}).is_same(AABB({0, 0, 0}, {1, 1, 1})));
}

TEST_CASE("AABB: intersects")
{
}

TEST_CASE("AABB: encloses")
{
    CHECK(AABB({0,0,0}, {1,1,1}).encloses(AABB({0,0,0},{0.5,0.5,0.5})));
    CHECK(AABB({0,0,0}, {1,1,1}).encloses(AABB({0,0,0},{0,0,0})));
    CHECK(!AABB({0,0,0}, {1,1,1}).encloses(AABB({0,0,0},{1.5,1.5,1.5})));
    CHECK(!AABB({0,0,0}, {1,1,1}).encloses(AABB({1,1,1},{1,1,1})));
    CHECK(!AABB({0,0,0}, {1,1,1}).encloses(AABB({1,1,1},{0,0,0})));
}

TEST_CASE("AABB: box intersection")
{
}