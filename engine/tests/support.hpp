#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

#include "aero/solver.hpp"

namespace aero::testing_support {

inline std::size_t at(const Solver& s, int x, int y) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(s.nx())
        + static_cast<std::size_t>(x);
}

// Channel along x: periodic, with resting walls at the bottom and the top.
inline Config channel(int nx, int ny, double viscosity) {
    Config c;
    c.nx = nx;
    c.ny = ny;
    c.viscosity = viscosity;
    c.bottom.kind = EdgeKind::wall;
    c.top.kind = EdgeKind::wall;
    return c;
}

inline Config closed_box(int n, double viscosity) {
    Config c = channel(n, n, viscosity);
    c.left.kind = EdgeKind::wall;
    c.right.kind = EdgeKind::wall;
    return c;
}

}  // namespace aero::testing_support
