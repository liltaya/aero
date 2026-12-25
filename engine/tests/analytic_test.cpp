// Flows with an exact solution of the Navier-Stokes equations.
#include "aero/solver.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "support.hpp"

using namespace aero;
using testing_support::at;
using testing_support::channel;

namespace {

// Largest deviation from the parabola between half-way walls, relative to its peak.
double poiseuille_error(double magic) {
    const int ny = 32;
    const double viscosity = 0.1, force = 1e-5;
    Config config = channel(4, ny, viscosity);
    config.force_x = force;
    config.magic = magic;
    Solver solver(config);
    solver.step(60000);
    const double peak = force * ny * ny / (8.0 * viscosity);
    double worst = 0.0;
    for (int y = 0; y < ny; ++y) {
        const double wall_distance = y + 0.5;
        const double exact = force / (2.0 * viscosity) * wall_distance * (ny - wall_distance);
        worst = std::max(worst, std::abs(solver.velocity_x()[at(solver, 1, y)] - exact));
    }
    return worst / peak;
}

// Relative L2 error of a decaying Taylor-Green vortex after the same physical time.
double taylor_green_error(int n) {
    const double viscosity = 0.02;
    const double amplitude = 0.04 * 32.0 / n;       // diffusive scaling: Mach falls with 1/n
    const int steps = 400 * (n / 32) * (n / 32);
    const double k = 2.0 * std::numbers::pi / n;
    Config config;
    config.nx = n;
    config.ny = n;
    config.viscosity = viscosity;
    Solver solver(config);

    const auto cells = static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
    std::vector<double> rho(cells), ux(cells), uy(cells);
    const auto field = [&](double t, std::vector<double>& u, std::vector<double>& v,
                           std::vector<double>* density) {
        const double decay = std::exp(-2.0 * viscosity * k * k * t);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const double px = k * (x + 0.5), py = k * (y + 0.5);
                const std::size_t c = at(solver, x, y);
                u[c] = -amplitude * decay * std::cos(px) * std::sin(py);
                v[c] = amplitude * decay * std::sin(px) * std::cos(py);
                if (density) {
                    const double pressure = -0.25 * amplitude * amplitude * decay * decay
                        * (std::cos(2.0 * px) + std::cos(2.0 * py));
                    (*density)[c] = 1.0 + 3.0 * pressure;
                }
            }
        }
    };
    field(0.0, ux, uy, &rho);
    solver.initialize(rho, ux, uy);
    solver.step(steps);

    std::vector<double> exact_x(cells), exact_y(cells);
    field(steps, exact_x, exact_y, nullptr);
    double difference = 0.0, norm = 0.0;
    for (std::size_t c = 0; c < cells; ++c) {
        difference += std::pow(solver.velocity_x()[c] - exact_x[c], 2)
            + std::pow(solver.velocity_y()[c] - exact_y[c], 2);
        norm += exact_x[c] * exact_x[c] + exact_y[c] * exact_y[c];
    }
    return std::sqrt(difference / norm);
}

}  // namespace

TEST(AnalyticTest, CouetteProfileIsLinearBetweenHalfWayWalls) {
    const int ny = 32;
    const double lid = 0.05;
    Config config = channel(4, ny, 0.1);
    config.top.ux = lid;
    Solver solver(config);
    solver.step(40000);
    for (int y = 0; y < ny; ++y) {
        EXPECT_NEAR(solver.velocity_x()[at(solver, 2, y)], lid * (y + 0.5) / ny, 1e-12) << y;
        EXPECT_NEAR(solver.velocity_y()[at(solver, 2, y)], 0.0, 1e-12);
    }
}

TEST(AnalyticTest, PoiseuilleIsExactWithTheMagicParameter) {
    EXPECT_LT(poiseuille_error(3.0 / 16.0), 1e-10);
}

TEST(AnalyticTest, AnotherMagicParameterMovesTheWalls) {
    // The control for the test above: with 1/4 the walls are no longer half-way.
    const double error = poiseuille_error(0.25);
    EXPECT_GT(error, 1e-4);
    EXPECT_LT(error, 1e-2);
}

TEST(AnalyticTest, TaylorGreenVortexConvergesWithSecondOrder) {
    const double coarse = taylor_green_error(32);
    const double fine = taylor_green_error(64);
    EXPECT_LT(coarse, 5e-3);
    const double order = std::log2(coarse / fine);
    EXPECT_GT(order, 1.8);
    EXPECT_LT(order, 2.2);
}
