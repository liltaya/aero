#include "aero/scaling.hpp"

#include <cmath>
#include <initializer_list>
#include <stdexcept>

namespace aero {

Scales scale(const Physical& flow, double cells_per_length, double velocity_lb) {
    for (const double value : {flow.length, flow.velocity, flow.viscosity, flow.density,
                               cells_per_length, velocity_lb}) {
        if (!std::isfinite(value) || !(value > 0.0)) {
            throw std::invalid_argument("every scale must be positive and finite");
        }
    }
    Scales s;
    s.cell = flow.length / cells_per_length;
    s.step = velocity_lb * s.cell / flow.velocity;
    s.velocity_lb = velocity_lb;
    s.viscosity_lb = flow.viscosity * s.step / (s.cell * s.cell);
    s.relaxation_time = 3.0 * s.viscosity_lb + 0.5;
    s.reynolds = flow.velocity * flow.length / flow.viscosity;
    s.mach = velocity_lb * std::sqrt(3.0);
    s.cell_reynolds = velocity_lb / s.viscosity_lb;
    return s;
}

// The limits are rules of thumb from the lattice Boltzmann literature (Krueger et al.
// 2017, chapter 7), not sharp stability bounds.
std::vector<Warning> check(const Scales& s) {
    std::vector<Warning> found;
    if (s.velocity_lb > 0.3) {
        found.push_back({"velocity-too-high",
            "The lattice velocity is above 0.3. The run will most likely diverge."});
    } else if (s.velocity_lb > 0.1) {
        found.push_back({"compressibility",
            "The lattice velocity is above 0.1. The density then varies by more than about "
            "1.5 %, and the error from compressibility grows with its square."});
    }
    if (s.relaxation_time < 0.505) {
        found.push_back({"relaxation-near-limit",
            "The relaxation time is within 0.005 of its limit 0.5. Use more cells or a "
            "higher lattice velocity."});
    }
    if (s.relaxation_time > 2.0) {
        found.push_back({"relaxation-high",
            "The relaxation time is above 2. The time step is coarse for this viscosity. "
            "Use a lower lattice velocity."});
    }
    if (s.cell_reynolds > 20.0) {
        found.push_back({"under-resolved",
            "The Reynolds number of one cell is above 20. Shear layers are thinner than "
            "the grid can show."});
    }
    if (s.reynolds > 1000.0) {
        found.push_back({"no-turbulence-model",
            "The Reynolds number is above 1000. The solver has no turbulence model, and a "
            "two-dimensional flow cannot become turbulent the way a real one does."});
    }
    return found;
}

}  // namespace aero
