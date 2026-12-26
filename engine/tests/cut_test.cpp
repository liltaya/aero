// Surfaces that lie between cell centres: cuts and interpolated bounce-back.
#include "aero/geometry.hpp"
#include "aero/lattice.hpp"
#include "aero/solver.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "support.hpp"

using namespace aero;
using testing_support::at;
using testing_support::channel;

namespace {

// Channel whose lower wall is a body with its surface at height `wall`, anywhere between
// two rows of cell centres. Returns the largest error of the velocity relative to the
// largest exact velocity.
double wall_error(int ny, double wall, bool cut, double force, double lid, double viscosity) {
    const int nx = 4;
    Config config = channel(nx, ny, viscosity);
    config.force_x = force;
    config.top.ux = lid;
    Solver solver(config);
    const int rows = static_cast<int>(std::floor(wall - 0.5)) + 1;  // centres below the surface
    Mask mask(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny), 0);
    std::fill(mask.begin(), mask.begin() + rows * nx, std::uint8_t{1});
    solver.set_obstacles(mask);
    if (cut) {
        // The channel is periodic along x, so the cuts are listed by hand: straight
        // down and the two diagonals, all at the same share of their link.
        std::vector<Cut> cuts;
        for (int x = 0; x < nx; ++x) {
            for (const int direction : {4, 7, 8}) {
                cuts.push_back({x, rows, direction, rows + 0.5 - wall});
            }
        }
        solver.set_cuts(cuts);
    }
    solver.step(static_cast<std::int64_t>(14.0 * ny * ny / viscosity));
    double worst = 0.0;
    double scale = 0.0;
    for (int y = rows; y < ny; ++y) {
        const double d = y + 0.5 - wall;
        const double exact = lid > 0.0
            ? lid * d / (ny - wall)
            : force / (2.0 * viscosity) * d * (ny - wall - d);
        worst = std::max(worst, std::abs(solver.velocity_x()[at(solver, 1, y)] - exact));
        scale = std::max(scale, std::abs(exact));
    }
    return worst / scale;
}

Solver tunnel(bool cut, double fraction_override = -1.0) {
    const int nx = 96, ny = 40;
    Config c = channel(nx, ny, 0.02);
    c.left.kind = EdgeKind::velocity;
    c.left.ux = 0.06;
    c.right.kind = EdgeKind::pressure;
    Solver solver(c);
    Mask mask(static_cast<std::size_t>(nx) * ny, 0);
    fill_circle(mask, nx, ny, {24.3, 19.6}, 5.2);
    solver.set_obstacles(mask);
    if (cut) {
        std::vector<Cut> cuts = cut_circle(mask, nx, ny, {24.3, 19.6}, 5.2);
        if (fraction_override > 0.0) {
            for (Cut& one : cuts) one.fraction = fraction_override;
        }
        solver.set_cuts(cuts);
    }
    solver.initialize(1.0, 0.06, 0.0);
    return solver;
}

}  // namespace

TEST(CutTest, AShearFlowSeesTheWallExactlyWhereItIs) {
    for (const double wall : {3.1, 3.3, 3.7, 3.9}) {
        // Without cuts the wall is taken to be at 3.0 or 4.0.
        EXPECT_GT(wall_error(24, wall, false, 0.0, 0.05, 0.1), 4e-3) << wall;
        EXPECT_LT(wall_error(24, wall, true, 0.0, 0.05, 0.1), 1e-11) << wall;
    }
}

TEST(CutTest, AChannelFlowConvergesWithSecondOrder) {
    // The surface stays at the same share of the channel while the grid is refined.
    const double coarse = wall_error(24, 3.3, true, 1e-6, 0.0, 0.1);
    const double fine = wall_error(48, 6.6, true, 1e-6, 0.0, 0.1);
    const double staircase = wall_error(24, 3.3, false, 1e-6, 0.0, 0.1);
    EXPECT_LT(coarse, 0.1 * staircase);
    EXPECT_GT(std::log2(coarse / fine), 1.8);
}

TEST(CutTest, CutsAtOneHalfAreTheHalfWayRule) {
    Solver plain = tunnel(false);
    Solver half = tunnel(true, 0.5);
    EXPECT_EQ(half.cut_links(), 0u);
    plain.step(300);
    half.step(300);
    for (std::size_t c = 0; c < plain.density().size(); ++c) {
        ASSERT_EQ(plain.velocity_x()[c], half.velocity_x()[c]) << c;
        ASSERT_EQ(plain.density()[c], half.density()[c]) << c;
    }
    EXPECT_EQ(plain.force().x, half.force().x);
}

TEST(CutTest, CutsChangeTheFlowAndNewObstaclesRemoveThem) {
    Solver plain = tunnel(false);
    Solver curved = tunnel(true);
    EXPECT_GT(curved.cut_links(), 40u);
    plain.step(2000);
    curved.step(2000);
    ASSERT_FALSE(curved.diverged());
    // The same body, so the same drag to within a few percent, but not the same number.
    EXPECT_NE(plain.force().x, curved.force().x);
    EXPECT_NEAR(curved.force().x / plain.force().x, 1.0, 0.05);

    Mask empty(curved.density().size(), 0);
    empty[at(curved, 30, 20)] = 1;
    curved.set_obstacles(empty);
    EXPECT_EQ(curved.cut_links(), 0u);
}

TEST(CutTest, DragOnACutBodyBalancesTheForceThatDrivesTheFlow) {
    const int n = 32;
    const double force = 1e-6;
    Config config;
    config.nx = n;
    config.ny = n;
    config.viscosity = 0.1;
    config.force_x = force;
    Solver solver(config);
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    fill_circle(mask, n, n, {16.3, 15.8}, 5.2);
    solver.set_obstacles(mask);
    solver.set_cuts(cut_circle(mask, n, n, {16.3, 15.8}, 5.2));
    const double mass = solver.mass();
    solver.step(40000);
    ASSERT_FALSE(solver.diverged());
    const double driven = force * static_cast<double>(solver.fluid_cells());
    EXPECT_NEAR(solver.force().x / driven, 1.0, 1e-7);
    // Interpolated bounce-back does not keep mass exactly. In this closed box the loss
    // is five parts in ten thousand over 40000 steps; a tunnel replaces it at the inlet.
    EXPECT_LT(std::abs(solver.mass() / mass - 1.0), 1e-3);
    EXPECT_GT(std::abs(solver.mass() / mass - 1.0), 1e-6);
}

TEST(CutTest, CutsOfACircleLieOnTheCircle) {
    const int n = 40;
    const Point centre{20.3, 19.6};
    const double radius = 7.4;
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    fill_circle(mask, n, n, centre, radius);
    const std::vector<Cut> cuts = cut_circle(mask, n, n, centre, radius);

    // One cut for every link from a fluid cell into the body.
    std::size_t links = 0;
    for (int y = 1; y < n - 1; ++y) {
        for (int x = 1; x < n - 1; ++x) {
            if (mask[static_cast<std::size_t>(y * n + x)]) continue;
            for (std::size_t d = 1; d < 9; ++d) {
                links += mask[static_cast<std::size_t>((y + d2q9::cy[d]) * n + x + d2q9::cx[d])];
            }
        }
    }
    EXPECT_EQ(cuts.size(), links);
    for (const Cut& cut : cuts) {
        const auto d = static_cast<std::size_t>(cut.direction);
        const double px = cut.x + 0.5 + cut.fraction * d2q9::cx[d] - centre.x;
        const double py = cut.y + 0.5 + cut.fraction * d2q9::cy[d] - centre.y;
        ASSERT_NEAR(std::hypot(px, py), radius, 1e-12);
        ASSERT_GT(cut.fraction, 0.0);
        ASSERT_LE(cut.fraction, 1.0);
    }
    // A circle elsewhere is not what these links run into.
    EXPECT_TRUE(cut_circle(mask, n, n, {5.0, 5.0}, 2.0).empty());
}

TEST(CutTest, CutsOfAPolygonLieOnItsEdges) {
    const int n = 24;
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    // Faces at x = 8.3 and 15.8, y = 9.1 and 14.6.
    const std::vector<Point> box = rectangle({12.05, 11.85}, 7.5, 5.5);
    fill_polygon(mask, n, n, box);
    const std::vector<Cut> cuts = cut_polygon(mask, n, n, box);
    ASSERT_FALSE(cuts.empty());
    int straight = 0;
    for (const Cut& cut : cuts) {
        const auto d = static_cast<std::size_t>(cut.direction);
        const double x = cut.x + 0.5 + cut.fraction * d2q9::cx[d];
        const double y = cut.y + 0.5 + cut.fraction * d2q9::cy[d];
        const bool on_side = std::abs(x - 8.3) < 1e-12 || std::abs(x - 15.8) < 1e-12;
        const bool on_cap = std::abs(y - 9.1) < 1e-12 || std::abs(y - 14.6) < 1e-12;
        ASSERT_TRUE(on_side || on_cap) << cut.x << " " << cut.y << " " << cut.direction;
        if (cut.direction == 1 && cut.y == 11) {  // towards +x into the left face
            EXPECT_EQ(cut.x, 7);
            EXPECT_NEAR(cut.fraction, 0.8, 1e-12);
            ++straight;
        }
    }
    EXPECT_EQ(straight, 1);
    const std::vector<Point> two{{1.0, 1.0}, {5.0, 5.0}};
    EXPECT_THROW(cut_polygon(mask, n, n, two), std::invalid_argument);
    EXPECT_THROW(cut_circle(mask, n, n, {5.0, 5.0}, 0.0), std::invalid_argument);
    EXPECT_THROW(cut_circle(Mask(7, 0), n, n, {5.0, 5.0}, 2.0), std::invalid_argument);
}

TEST(CutTest, CutsThatCannotBeAreRefused) {
    Solver solver = tunnel(false);
    const std::vector<Cut> good = cut_circle(
        Mask(solver.obstacles().begin(), solver.obstacles().end()), 96, 40, {24.3, 19.6}, 5.2);
    const Cut one = good.front();
    const auto refuse = [&](Cut bad) {
        const std::vector<Cut> list{bad};
        EXPECT_THROW(solver.set_cuts(list), std::invalid_argument);
    };
    refuse({-1, one.y, one.direction, 0.3});
    refuse({one.x, one.y, 0, 0.3});
    refuse({one.x, one.y, 9, 0.3});
    refuse({one.x, one.y, one.direction, 0.0});
    refuse({one.x, one.y, one.direction, 1.2});
    refuse({one.x, one.y, one.direction, NAN});
    refuse({2, 2, 1, 0.3});       // fluid on both ends
    refuse({24, 19, 1, 0.3});     // starts inside the body
    EXPECT_EQ(solver.cut_links(), 0u);   // a refused list changes nothing
    solver.set_cuts(good);
    EXPECT_GT(solver.cut_links(), 40u);
    solver.set_cuts({});
    EXPECT_EQ(solver.cut_links(), 0u);
}
