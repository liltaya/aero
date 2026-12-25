#include "aero/geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

using namespace aero;

namespace {

int count(const Mask& mask) {
    return static_cast<int>(std::count_if(mask.begin(), mask.end(), [](auto v) { return v != 0; }));
}

}  // namespace

TEST(GeometryTest, CircleCoversItsAreaAndKeepsItsSymmetry) {
    const int n = 200;
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    fill_circle(mask, n, n, {100.0, 100.0}, 40.0, 3);
    EXPECT_NEAR(count(mask), std::numbers::pi * 1600.0, 0.005 * std::numbers::pi * 1600.0);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const auto here = mask[static_cast<std::size_t>(y) * n + x];
            ASSERT_EQ(here, mask[static_cast<std::size_t>(n - 1 - y) * n + (n - 1 - x)]);
            ASSERT_TRUE(here == 0 || here == 3);
        }
    }
}

TEST(GeometryTest, PolygonFillsTheCellsWhoseCentresItContains) {
    Mask mask(20 * 10, 0);
    fill_polygon(mask, 20, 10, rectangle({10.0, 5.0}, 6.0, 4.0));
    EXPECT_EQ(count(mask), 24);
    EXPECT_EQ(mask[3 * 20 + 7], 1);
    EXPECT_EQ(mask[3 * 20 + 6], 0);
    // A triangle: half of the square it is cut from, to within the cells on the diagonal.
    Mask half(40 * 40, 0);
    const std::vector<Point> triangle{{0.0, 0.0}, {40.0, 0.0}, {0.0, 40.0}};
    fill_polygon(half, 40, 40, triangle);
    EXPECT_NEAR(count(half), 800, 40);
    // Parts outside the grid are cut off without an error.
    Mask edge(10 * 10, 0);
    fill_polygon(edge, 10, 10, rectangle({0.0, 5.0}, 4.0, 2.0));
    EXPECT_EQ(count(edge), 4);
}

TEST(GeometryTest, ShapesThatAreNotShapesAreRefused) {
    Mask mask(100, 0);
    const std::vector<Point> two{{1.0, 1.0}, {5.0, 5.0}};
    const std::vector<Point> flat{{1.0, 1.0}, {5.0, 5.0}, {9.0, 9.0}};
    const std::vector<Point> broken{{1.0, 1.0}, {5.0, NAN}, {9.0, 2.0}};
    EXPECT_THROW(fill_polygon(mask, 10, 10, two), std::invalid_argument);
    EXPECT_THROW(fill_polygon(mask, 10, 10, flat), std::invalid_argument);
    EXPECT_THROW(fill_polygon(mask, 10, 10, broken), std::invalid_argument);
    EXPECT_THROW(fill_polygon(mask, 10, 9, rectangle({5, 5}, 2, 2)), std::invalid_argument);
    EXPECT_THROW(fill_circle(mask, 10, 10, {5.0, 5.0}, 0.0), std::invalid_argument);
    EXPECT_THROW(fill_circle(mask, 10, 10, {5.0, 5.0}, 2.0, 0), std::invalid_argument);
    EXPECT_THROW(naca4(0.0, 0.0, 0.0, 1.0), std::invalid_argument);
    EXPECT_THROW(naca4(0.02, 0.0, 0.12, 1.0), std::invalid_argument);
    EXPECT_EQ(count(mask), 0);
}

TEST(GeometryTest, Naca0012IsSymmetricAndTwelvePercentThick) {
    const std::vector<Point> outline = naca4(0.0, 0.0, 0.12, 100.0, 200);
    double top = 0.0, bottom = 0.0, top_at = 0.0;
    for (const Point& p : outline) {
        if (p.y > top) {
            top = p.y;
            top_at = p.x;
        }
        bottom = std::min(bottom, p.y);
        EXPECT_GE(p.x, 0.0);
        EXPECT_LE(p.x, 100.0 + 1e-9);
    }
    EXPECT_NEAR(top, 6.0, 0.01);
    EXPECT_NEAR(bottom, -6.0, 0.01);
    EXPECT_NEAR(top_at, 30.0, 0.5);  // thickest at 30 % of the chord
    // Area of the closed-trailing-edge section: 0.6851 t c^2 minus the closing term.
    EXPECT_NEAR(std::abs(polygon_area(outline)), 0.12 * 1e4 * 0.6851 * 0.9975, 8.0);
}

TEST(GeometryTest, Naca2412HasItsCamberWhereTheDigitsSay) {
    const std::vector<Point> outline = naca4(0.02, 0.4, 0.12, 1.0, 400);
    // Mean of upper and lower surface near 40 % chord is the camber line: 2 % there.
    double upper = 0.0, lower = 0.0;
    for (const Point& p : outline) {
        if (std::abs(p.x - 0.4) < 2e-3) (p.y > 0.02 ? upper : lower) = p.y;
    }
    EXPECT_NEAR(0.5 * (upper + lower), 0.02, 5e-4);
}

TEST(GeometryTest, APositiveAngleOfAttackLiftsTheNose) {
    const std::vector<Point> chord{{0.0, 0.0}, {1.0, 0.0}};
    const auto turned = place(chord, std::numbers::pi / 2.0, {1.0, 0.0}, {10.0, 20.0});
    // Turning about the trailing edge by a quarter turn puts the nose straight above it.
    EXPECT_NEAR(turned[0].x, 11.0, 1e-12);
    EXPECT_NEAR(turned[0].y, 21.0, 1e-12);
    EXPECT_NEAR(turned[1].x, 11.0, 1e-12);
    EXPECT_NEAR(turned[1].y, 20.0, 1e-12);
}
