#include "aero/geometry.hpp"
#include "aero/solver.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "support.hpp"

using namespace aero;
using testing_support::at;
using testing_support::closed_box;

namespace {

Config wind_tunnel(int nx, int ny, int threads) {
    Config c;
    c.nx = nx;
    c.ny = ny;
    c.viscosity = 0.02;
    c.threads = threads;
    c.left.kind = EdgeKind::velocity;
    c.left.ux = 0.06;
    c.right.kind = EdgeKind::pressure;
    c.bottom.kind = EdgeKind::wall;
    c.top.kind = EdgeKind::wall;
    return c;
}

Solver tunnel_with_cylinder(int threads) {
    const int nx = 96, ny = 40;
    Solver solver(wind_tunnel(nx, ny, threads));
    Mask mask(static_cast<std::size_t>(nx) * ny, 0);
    fill_circle(mask, nx, ny, {24.0, 19.0}, 5.0);
    solver.set_obstacles(mask);
    solver.initialize(1.0, 0.06, 0.0);
    return solver;
}

}  // namespace

TEST(ConservationTest, PeriodicBoxKeepsMassAndMomentum) {
    const int n = 24;
    Config config;
    config.nx = n;
    config.ny = n;
    config.viscosity = 0.01;
    Solver solver(config);
    const auto cells = static_cast<std::size_t>(n) * n;
    std::vector<double> rho(cells), ux(cells), uy(cells);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const double a = 2.0 * std::numbers::pi * x / n, b = 2.0 * std::numbers::pi * y / n;
            rho[at(solver, x, y)] = 1.0 + 0.02 * std::sin(a + 2.0 * b);
            ux[at(solver, x, y)] = 0.03 + 0.05 * std::sin(b);
            uy[at(solver, x, y)] = -0.01 + 0.04 * std::cos(a);
        }
    }
    solver.initialize(rho, ux, uy);
    const auto momentum = [&] {
        Force total;
        for (std::size_t c = 0; c < cells; ++c) {
            total.x += solver.density()[c] * solver.velocity_x()[c];
            total.y += solver.density()[c] * solver.velocity_y()[c];
        }
        return total;
    };
    const double mass = solver.mass();
    const Force before = momentum();
    solver.step(500);
    ASSERT_FALSE(solver.diverged());
    EXPECT_NEAR(solver.mass() / mass, 1.0, 1e-13);
    EXPECT_NEAR(momentum().x, before.x, 1e-11);
    EXPECT_NEAR(momentum().y, before.y, 1e-11);
}

TEST(ConservationTest, ClosedBoxWithAMovingLidAndABodyKeepsItsMass) {
    const int n = 32;
    Config config = closed_box(n, 0.02);
    config.top.ux = 0.08;
    Solver solver(config);
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    fill_circle(mask, n, n, {12.0, 14.0}, 4.0);
    solver.set_obstacles(mask);
    const double mass = solver.mass();
    solver.step(5000);
    ASSERT_FALSE(solver.diverged());
    EXPECT_NEAR(solver.mass() / mass, 1.0, 1e-12);
    // The lid drags the fluid below it along.
    EXPECT_GT(solver.velocity_x()[at(solver, n / 2, n - 1)], 0.03);
}

TEST(ConservationTest, DragOnABodyBalancesTheForceThatDrivesTheFlow) {
    // Periodic in both directions: in a steady flow, all momentum the body force puts
    // into the fluid has to leave through the only solid there is.
    const int n = 32;
    const double force = 1e-6;
    Config config;
    config.nx = n;
    config.ny = n;
    config.viscosity = 0.1;
    config.force_x = force;
    Solver solver(config);
    Mask mask(static_cast<std::size_t>(n) * n, 0);
    fill_polygon(mask, n, n, rectangle({16.0, 16.0}, 8.0, 8.0));
    solver.set_obstacles(mask);
    solver.step(40000);
    ASSERT_FALSE(solver.diverged());
    const double driven = force * static_cast<double>(solver.fluid_cells());
    EXPECT_NEAR(solver.force().x / driven, 1.0, 1e-6);
    EXPECT_NEAR(solver.force().y / driven, 0.0, 1e-9);
}

TEST(ConservationTest, FieldsDoNotDependOnTheNumberOfThreads) {
    Solver one = tunnel_with_cylinder(1);
    Solver two = tunnel_with_cylinder(2);
    one.step(300);
    two.step(300);
    ASSERT_FALSE(one.diverged());
    for (std::size_t c = 0; c < one.density().size(); ++c) {
        ASSERT_EQ(one.density()[c], two.density()[c]) << c;
        ASSERT_EQ(one.velocity_x()[c], two.velocity_x()[c]) << c;
        ASSERT_EQ(one.velocity_y()[c], two.velocity_y()[c]) << c;
    }
}

TEST(ConservationTest, ARunCanBeRepeatedExactly) {
    Solver first = tunnel_with_cylinder(2);
    Solver second = tunnel_with_cylinder(2);
    first.step(200);
    second.step(120);
    second.step(80);
    for (std::size_t c = 0; c < first.density().size(); ++c) {
        ASSERT_EQ(first.velocity_x()[c], second.velocity_x()[c]) << c;
    }
    EXPECT_EQ(first.force().x, second.force().x);
    EXPECT_EQ(second.steps(), 200);
}
