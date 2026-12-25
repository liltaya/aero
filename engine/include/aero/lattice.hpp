#pragma once

#include <array>
#include <cstddef>

// The D2Q9 velocity set. Direction 0 rests, 1 to 4 lie along the axes, 5 to 8 along the
// diagonals. Lengths are in cells and times in steps, so the speed of sound is 1/sqrt(3).
namespace aero::d2q9 {

inline constexpr int q = 9;
inline constexpr std::array<int, q> cx{0, 1, 0, -1, 0, 1, -1, -1, 1};
inline constexpr std::array<int, q> cy{0, 0, 1, 0, -1, 1, 1, -1, -1};
inline constexpr std::array<int, q> opposite{0, 3, 4, 1, 2, 7, 8, 5, 6};
inline constexpr std::array<double, q> weight{
    4.0 / 9.0, 1.0 / 9.0, 1.0 / 9.0, 1.0 / 9.0, 1.0 / 9.0,
    1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0,
};
inline constexpr double sound_speed_squared = 1.0 / 3.0;

// Second-order equilibrium of the incompressible Navier-Stokes limit.
constexpr double equilibrium(int i, double density, double ux, double uy) {
    const auto k = static_cast<std::size_t>(i);
    const double cu = cx[k] * ux + cy[k] * uy;
    return weight[k] * density * (1.0 + 3.0 * cu + 4.5 * cu * cu - 1.5 * (ux * ux + uy * uy));
}

}  // namespace aero::d2q9
