#pragma once

#include <string>
#include <vector>

// Conversion between a physical flow and the lattice. The lattice sets the cell size and
// the step to one, so a run is fixed by two free choices: how many cells resolve the
// reference length, and which lattice velocity stands for the reference velocity.
namespace aero {

struct Physical {
    double length = 1.0;     // m, reference length
    double velocity = 1.0;   // m/s, reference velocity
    double viscosity = 1e-5; // m^2/s, kinematic
    double density = 1.0;    // kg/m^3
};

struct Scales {
    double cell = 0.0;          // m per cell
    double step = 0.0;          // s per step
    double velocity_lb = 0.0;   // reference velocity in cells per step
    double viscosity_lb = 0.0;  // cells^2 per step
    double relaxation_time = 0.0;
    double reynolds = 0.0;
    double mach = 0.0;          // velocity_lb over the lattice speed of sound
    double cell_reynolds = 0.0; // velocity_lb / viscosity_lb

    double velocity(double lattice) const { return lattice * cell / step; }
    // Gauge pressure from a lattice density, for a reference density of one.
    double pressure(double lattice_density, double physical_density) const {
        return (lattice_density - 1.0) / 3.0 * physical_density * (cell / step) * (cell / step);
    }
    // Force per unit depth on a body, from the lattice force.
    double force(double lattice, double physical_density) const {
        return lattice * physical_density * cell * cell * cell / (step * step);
    }
};

// Throws std::invalid_argument unless every input is positive and finite.
Scales scale(const Physical& flow, double cells_per_length, double velocity_lb);

struct Warning {
    std::string code;
    std::string text;
};

// Reasons to distrust a run with these scales. An empty list is not a proof of accuracy.
std::vector<Warning> check(const Scales& scales);

}  // namespace aero
