#include "aero/lattice.hpp"

#include <gtest/gtest.h>

using namespace aero::d2q9;

TEST(LatticeTest, WeightsAreIsotropicUpToFourthOrder) {
    double m0 = 0, mx = 0, my = 0, mxx = 0, mxy = 0, myy = 0, mxxyy = 0, mxxxx = 0;
    for (std::size_t i = 0; i < q; ++i) {
        m0 += weight[i];
        mx += weight[i] * cx[i];
        my += weight[i] * cy[i];
        mxx += weight[i] * cx[i] * cx[i];
        mxy += weight[i] * cx[i] * cy[i];
        myy += weight[i] * cy[i] * cy[i];
        mxxyy += weight[i] * cx[i] * cx[i] * cy[i] * cy[i];
        mxxxx += weight[i] * cx[i] * cx[i] * cx[i] * cx[i];
    }
    EXPECT_NEAR(m0, 1.0, 1e-15);
    EXPECT_NEAR(mx, 0.0, 1e-15);
    EXPECT_NEAR(my, 0.0, 1e-15);
    EXPECT_NEAR(mxx, sound_speed_squared, 1e-15);
    EXPECT_NEAR(myy, sound_speed_squared, 1e-15);
    EXPECT_NEAR(mxy, 0.0, 1e-15);
    // Isotropy of the fourth moment needs <xxxx> = 3 <xxyy>.
    EXPECT_NEAR(mxxyy, 1.0 / 9.0, 1e-15);
    EXPECT_NEAR(mxxxx, 3.0 * mxxyy, 1e-15);
}

TEST(LatticeTest, OppositeDirectionsAreOpposite) {
    for (std::size_t i = 0; i < q; ++i) {
        const auto j = static_cast<std::size_t>(opposite[i]);
        EXPECT_EQ(cx[i], -cx[j]);
        EXPECT_EQ(cy[i], -cy[j]);
        EXPECT_EQ(weight[i], weight[j]);
        EXPECT_EQ(static_cast<std::size_t>(opposite[j]), i);
    }
}

TEST(LatticeTest, EquilibriumCarriesDensityMomentumAndStress) {
    const double rho = 1.07, ux = 0.04, uy = -0.03;
    double m0 = 0, jx = 0, jy = 0, pxx = 0, pxy = 0, pyy = 0;
    for (int i = 0; i < q; ++i) {
        const auto ii = static_cast<std::size_t>(i);
        const double f = equilibrium(i, rho, ux, uy);
        m0 += f;
        jx += f * cx[ii];
        jy += f * cy[ii];
        pxx += f * cx[ii] * cx[ii];
        pxy += f * cx[ii] * cy[ii];
        pyy += f * cy[ii] * cy[ii];
    }
    EXPECT_NEAR(m0, rho, 1e-15);
    EXPECT_NEAR(jx, rho * ux, 1e-15);
    EXPECT_NEAR(jy, rho * uy, 1e-15);
    // Pressure rho / 3 plus the momentum flux.
    EXPECT_NEAR(pxx, rho * (sound_speed_squared + ux * ux), 1e-15);
    EXPECT_NEAR(pyy, rho * (sound_speed_squared + uy * uy), 1e-15);
    EXPECT_NEAR(pxy, rho * ux * uy, 1e-15);
}
