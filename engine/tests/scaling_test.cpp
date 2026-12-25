#include "aero/scaling.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

using namespace aero;

namespace {

bool warns(const Scales& s, const std::string& code) {
    const auto found = check(s);
    return std::any_of(found.begin(), found.end(), [&](const Warning& w) { return w.code == code; });
}

}  // namespace

TEST(ScalingTest, ACylinderInAirMapsToTheLatticeAndBack) {
    // 10 cm cylinder in air at 0.15 m/s: Re = 1000.
    const Physical air{0.1, 0.15, 1.5e-5, 1.2};
    const Scales s = scale(air, 100.0, 0.05);
    EXPECT_NEAR(s.reynolds, 1000.0, 1e-9);
    EXPECT_NEAR(s.cell, 1e-3, 1e-15);
    EXPECT_NEAR(s.step, 0.05 * 1e-3 / 0.15, 1e-15);
    // The Reynolds number is the same on the lattice.
    EXPECT_NEAR(s.velocity_lb * 100.0 / s.viscosity_lb, 1000.0, 1e-9);
    EXPECT_NEAR(s.relaxation_time, 0.5 + 3.0 * 0.005, 1e-12);
    EXPECT_NEAR(s.velocity(0.05), 0.15, 1e-12);
    // Dynamic pressure: half rho U^2 in both systems.
    const double lattice_density = 1.0 + 3.0 * 0.5 * 0.05 * 0.05;
    EXPECT_NEAR(s.pressure(lattice_density, 1.2), 0.5 * 1.2 * 0.15 * 0.15, 1e-12);
    // A drag coefficient of 1 on the lattice is one in newtons per metre too.
    const double lattice_force = 0.5 * 0.05 * 0.05 * 100.0;
    EXPECT_NEAR(s.force(lattice_force, 1.2), 0.5 * 1.2 * 0.15 * 0.15 * 0.1, 1e-12);
}

TEST(ScalingTest, WarningsNameWhatIsWrong) {
    const Physical flow{1.0, 1.0, 0.01, 1.0};  // Re = 100
    EXPECT_TRUE(check(scale(flow, 40.0, 0.05)).empty());
    EXPECT_TRUE(warns(scale(flow, 40.0, 0.15), "compressibility"));
    EXPECT_TRUE(warns(scale(flow, 40.0, 0.35), "velocity-too-high"));
    EXPECT_TRUE(warns(scale(flow, 40.0, 0.0005), "relaxation-high") == false);
    EXPECT_TRUE(warns(scale(flow, 400.0, 0.001), "relaxation-high") == false);
    EXPECT_TRUE(warns(scale({1.0, 1.0, 1.0, 1.0}, 40.0, 0.05), "relaxation-high"));
    const Physical fast{1.0, 1.0, 1e-5, 1.0};  // Re = 100000
    const Scales thin = scale(fast, 100.0, 0.05);
    EXPECT_TRUE(warns(thin, "relaxation-near-limit"));
    EXPECT_TRUE(warns(thin, "under-resolved"));
    EXPECT_TRUE(warns(thin, "no-turbulence-model"));
}

TEST(ScalingTest, ScalesMustBePositive) {
    EXPECT_THROW(scale({0.0, 1.0, 1.0, 1.0}, 10.0, 0.1), std::invalid_argument);
    EXPECT_THROW(scale({1.0, 1.0, -1.0, 1.0}, 10.0, 0.1), std::invalid_argument);
    EXPECT_THROW(scale({1.0, 1.0, 1.0, 1.0}, 0.0, 0.1), std::invalid_argument);
    EXPECT_THROW(scale({1.0, 1.0, 1.0, 1.0}, 10.0, NAN), std::invalid_argument);
}
