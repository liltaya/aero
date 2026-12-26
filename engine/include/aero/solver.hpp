#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "aero/cut.hpp"

namespace aero {

// What lies beyond one edge of the domain. Every edge sits half a cell outside the
// outermost cell centres, so a domain of nx by ny cells is exactly nx by ny wide.
enum class EdgeKind : std::uint8_t {
    periodic,  // joined to the opposite edge, which must be periodic too
    wall,      // no slip; moves along itself when a velocity is given
    velocity,  // prescribed velocity, used as an inlet
    pressure,  // prescribed density, used as an outlet
};

struct Edge {
    EdgeKind kind = EdgeKind::periodic;
    double ux = 0.0;  // lattice units, for wall and velocity edges
    double uy = 0.0;
    // Optional velocity per cell along the edge. Replaces ux and uy when not empty.
    std::vector<double> profile_ux;
    std::vector<double> profile_uy;
    double density = 1.0;  // for pressure edges; pressure is density / 3
};

struct Config {
    int nx = 0;
    int ny = 0;
    double viscosity = 0.0;      // kinematic, in cells^2 per step
    double magic = 3.0 / 16.0;   // TRT parameter; 3/16 puts flat walls exactly half-way
    double force_x = 0.0;        // body force per volume
    double force_y = 0.0;
    Edge left, right, bottom, top;
    int threads = 0;             // 0 leaves the choice to OpenMP
};

struct Force {
    double x = 0.0;
    double y = 0.0;
};

// Two-relaxation-time lattice Boltzmann solver on a D2Q9 lattice.
//
// Fields are stored row by row: cell (x, y) is element y * nx + x. All quantities are in
// lattice units; scaling.hpp converts to and from physical ones.
class Solver {
public:
    // Throws std::invalid_argument when the configuration cannot be simulated.
    explicit Solver(Config config);

    // Marks solid cells. 0 is fluid, any other value is the number of a body. The
    // surface of a body is then half-way between a fluid cell and its solid neighbour.
    void set_obstacles(std::span<const std::uint8_t> mask);

    // Says where the surface really crosses the given links. Those links use the
    // interpolated bounce-back of Bouzidi, Firdaouss and Lallemand (2001) in place of
    // the half-way rule; all others keep it. set_obstacles removes every cut.
    void set_cuts(std::span<const Cut> cuts);
    std::size_t cut_links() const { return cut_links_; }

    // Starts from local equilibrium and resets the step counter.
    void initialize(double density = 1.0, double ux = 0.0, double uy = 0.0);
    void initialize(
        std::span<const double> density, std::span<const double> ux, std::span<const double> uy
    );

    // Multiplies the velocity of every wall and velocity edge. Raising it from 0 to 1
    // over many steps starts a flow without the pressure waves of a sudden start.
    void set_edge_scale(double scale);
    double edge_scale() const { return edge_scale_; }

    // Advances by up to `steps`. Stops at the first step in which a velocity reaches the
    // speed of sound or a value is not finite, and returns the number of steps done.
    std::int64_t step(std::int64_t steps = 1);

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    std::int64_t steps() const { return steps_; }
    bool diverged() const { return diverged_; }
    const Config& config() const { return config_; }

    std::span<const double> density() const { return rho_; }
    std::span<const double> velocity_x() const { return ux_; }
    std::span<const double> velocity_y() const { return uy_; }
    std::span<const std::uint8_t> obstacles() const { return solid_; }

    // Curl of the velocity, by central differences where both neighbours are fluid.
    std::vector<double> vorticity() const;

    // Force of the fluid on all bodies in the last step, by momentum exchange.
    Force force() const { return force_; }

    // Sum of the density over the fluid cells.
    double mass() const;
    double max_speed() const;
    std::size_t fluid_cells() const { return fluid_cells_; }

    double relaxation_time() const { return tau_plus_; }

private:
    void classify();
    void fill_edge_velocities();
    void write_equilibrium();

    Config config_;
    int nx_;
    int ny_;
    std::size_t cells_;
    double tau_plus_;
    double omega_plus_;
    double omega_minus_;

    std::array<std::vector<double>, 2> f_;  // 9 fields each, direction after direction
    int current_ = 0;
    std::vector<double> rho_, ux_, uy_;
    std::vector<std::uint8_t> solid_;
    std::vector<std::uint8_t> kind_;  // per cell: interior fluid, fluid at a boundary, solid
    // Per cell the row of cut_fraction_ that holds its eight link fractions, or -1.
    std::vector<std::int32_t> cut_index_;
    std::vector<double> cut_fraction_;  // by arriving direction; 0.5 is the half-way rule
    std::size_t cut_links_ = 0;
    // Velocity at the outlet, extrapolated before each step so the sweep order cannot matter.
    std::array<std::vector<double>, 4> outlet_ux_, outlet_uy_;
    std::array<std::vector<double>, 4> edge_ux_, edge_uy_;

    std::size_t fluid_cells_ = 0;
    std::int64_t steps_ = 0;
    double edge_scale_ = 1.0;
    bool diverged_ = false;
    Force force_;
};

}  // namespace aero
