#include "aero/geometry.hpp"
#include "aero/solver.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "support.hpp"

using namespace aero;
using testing_support::at;
using testing_support::channel;

namespace {

// Channel with a parabolic inlet on the left and a pressure outlet on the right.
Config driven_channel(int nx, int ny, double viscosity, double peak) {
    Config c = channel(nx, ny, viscosity);
    c.left.kind = EdgeKind::velocity;
    c.right.kind = EdgeKind::pressure;
    c.left.profile_ux.resize(static_cast<std::size_t>(ny));
    c.left.profile_uy.assign(static_cast<std::size_t>(ny), 0.0);
    for (int y = 0; y < ny; ++y) {
        const double d = y + 0.5;
        c.left.profile_ux[static_cast<std::size_t>(y)] = 4.0 * peak * d * (ny - d) / (ny * ny);
    }
    return c;
}

}  // namespace

TEST(BoundaryTest, InletAndOutletCarryADevelopedChannelFlow) {
    // Slow enough that the density changes by 0.1 % along the channel, so the
    // incompressible solution applies to within that.
    const int nx = 72, ny = 24;
    const double viscosity = 0.05, peak = 0.01;
    Solver solver(driven_channel(nx, ny, viscosity, peak));
    solver.step(30000);
    ASSERT_FALSE(solver.diverged());

    // The parabola that enters is a solution, so it has to arrive unchanged. Measured a
    // channel height before the outlet: the outlet is free of shear stress, which a
    // channel flow is not, and bends the profile over the last few cells.
    for (int y = 0; y < ny; ++y) {
        const double d = y + 0.5;
        const double exact = 4.0 * peak * d * (ny - d) / (ny * ny);
        EXPECT_NEAR(solver.velocity_x()[at(solver, 24, y)], exact, 3e-3 * peak) << y;
        EXPECT_NEAR(solver.velocity_y()[at(solver, 24, y)], 0.0, 1e-4 * peak) << y;
    }
    // Pressure falls by 8 nu rho U / H^2 per cell, and pressure is density / 3.
    const double gradient = 3.0 * 8.0 * viscosity * peak / (ny * ny);
    const double fall = (solver.density()[at(solver, 8, ny / 2)]
        - solver.density()[at(solver, 40, ny / 2)]) / 32.0;
    EXPECT_NEAR(fall, gradient, 0.01 * gradient);
    // The level is set by the outlet: density 1 half a cell beyond the last centre.
    const double above = solver.density()[at(solver, 24, ny / 2)] - 1.0;
    EXPECT_NEAR(above, gradient * (nx - 0.5 - 24), 0.05 * above);
}

TEST(BoundaryTest, ASymmetricBodyInASymmetricChannelFeelsNoLift) {
    const int nx = 120, ny = 40;
    Solver solver(driven_channel(nx, ny, 0.05, 0.05));
    Mask mask(static_cast<std::size_t>(nx) * ny, 0);
    fill_circle(mask, nx, ny, {30.0, 20.0}, 5.0);
    solver.set_obstacles(mask);
    solver.step(20000);
    ASSERT_FALSE(solver.diverged());
    EXPECT_GT(solver.force().x, 1e-4);
    EXPECT_LT(std::abs(solver.force().y), 1e-9 * solver.force().x);
    // No flow inside the body, and the mask is reported back.
    EXPECT_EQ(solver.velocity_x()[at(solver, 30, 20)], 0.0);
    EXPECT_EQ(solver.obstacles()[at(solver, 30, 20)], 1);
}

TEST(BoundaryTest, VorticityOfAShearFlowIsMinusItsGradient) {
    const int ny = 32;
    Config config = channel(8, ny, 0.1);
    config.top.ux = 0.064;
    Solver solver(config);
    solver.step(40000);
    const std::vector<double> curl = solver.vorticity();
    for (int y = 0; y < ny; ++y) {
        EXPECT_NEAR(curl[at(solver, 3, y)], -0.064 / ny, 1e-10) << y;  // also next to the walls
    }
}

TEST(BoundaryTest, EdgeScaleMultipliesTheWallVelocity) {
    const int ny = 16;
    const auto run = [&](double scale, int changes) {
        Config config = channel(4, ny, 0.1);
        config.top.ux = 0.06;
        Solver solver(config);
        // Reaching the scale in several jumps or in one must end in the same steady flow.
        for (int k = 1; k <= changes; ++k) {
            solver.set_edge_scale(scale * k / changes);
            solver.step(100);
        }
        solver.step(12000);
        return solver.velocity_x()[at(solver, 2, ny - 1)];
    };
    const double full = 0.06 * (ny - 0.5) / ny;
    EXPECT_NEAR(run(1.0, 1), full, 1e-12);
    EXPECT_NEAR(run(0.5, 1), 0.5 * full, 1e-12);
    EXPECT_NEAR(run(0.5, 5), 0.5 * full, 1e-12);
    EXPECT_NEAR(run(0.0, 1), 0.0, 1e-15);

    Config config = channel(4, ny, 0.1);
    config.top.ux = 0.3;
    Solver solver(config);
    EXPECT_EQ(solver.edge_scale(), 1.0);
    EXPECT_THROW(solver.set_edge_scale(-0.1), std::invalid_argument);
    EXPECT_THROW(solver.set_edge_scale(NAN), std::invalid_argument);
    EXPECT_THROW(solver.set_edge_scale(2.0), std::invalid_argument);  // 0.6 is supersonic
    EXPECT_EQ(solver.edge_scale(), 1.0);
}

TEST(BoundaryTest, ADivergingRunStopsAndSaysSo) {
    const int nx = 64, ny = 32;
    Config config = channel(nx, ny, 1e-5);
    config.left.kind = EdgeKind::velocity;
    config.left.ux = 0.45;
    config.right.kind = EdgeKind::pressure;
    Solver solver(config);
    Mask mask(static_cast<std::size_t>(nx) * ny, 0);
    fill_circle(mask, nx, ny, {16.0, 16.0}, 6.0);
    solver.set_obstacles(mask);
    const auto done = solver.step(5000);
    EXPECT_TRUE(solver.diverged());
    EXPECT_LT(done, 5000);
    EXPECT_EQ(solver.step(10), 0);  // and stays stopped
    solver.initialize();
    EXPECT_FALSE(solver.diverged());
}

TEST(BoundaryTest, ConfigurationsThatCannotRunAreRefused) {
    const auto with = [](auto change) {
        Config c = channel(16, 16, 0.05);
        change(c);
        return c;
    };
    EXPECT_NO_THROW(Solver(with([](Config&) {})));
    EXPECT_THROW(Solver(with([](Config& c) { c.nx = 2; })), std::invalid_argument);
    EXPECT_THROW(Solver(with([](Config& c) { c.viscosity = 0.0; })), std::invalid_argument);
    EXPECT_THROW(Solver(with([](Config& c) { c.viscosity = NAN; })), std::invalid_argument);
    EXPECT_THROW(Solver(with([](Config& c) { c.magic = -1.0; })), std::invalid_argument);
    EXPECT_THROW(Solver(with([](Config& c) { c.force_x = INFINITY; })), std::invalid_argument);
    EXPECT_THROW(Solver(with([](Config& c) { c.threads = -1; })), std::invalid_argument);
    // An inlet needs something other than a periodic edge opposite.
    EXPECT_THROW(
        Solver(with([](Config& c) { c.left.kind = EdgeKind::velocity; })), std::invalid_argument
    );
    EXPECT_THROW(Solver(with([](Config& c) { c.top.ux = 0.6; })), std::invalid_argument);
    EXPECT_THROW(
        Solver(with([](Config& c) { c.top.profile_ux = {0.1, 0.1}; })), std::invalid_argument
    );
    EXPECT_THROW(
        Solver(with([](Config& c) {
            c.left.kind = c.right.kind = EdgeKind::pressure;
            c.right.density = 0.0;
        })),
        std::invalid_argument
    );

    Solver solver(channel(16, 16, 0.05));
    EXPECT_THROW(solver.set_obstacles(Mask(10, 0)), std::invalid_argument);
    EXPECT_THROW(solver.set_obstacles(Mask(256, 1)), std::invalid_argument);  // no fluid left
    EXPECT_THROW(solver.initialize(-1.0), std::invalid_argument);
    EXPECT_THROW(solver.initialize(1.0, 0.7, 0.0), std::invalid_argument);
}
