// Cell updates per second for a channel with a cylinder.
// Usage: aero_benchmark [nx] [ny] [steps] [threads]
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "aero/geometry.hpp"
#include "aero/solver.hpp"

int main(int argc, char** argv) {
    const int nx = argc > 1 ? std::atoi(argv[1]) : 1024;
    const int ny = argc > 2 ? std::atoi(argv[2]) : 512;
    const int steps = argc > 3 ? std::atoi(argv[3]) : 200;
    const int threads = argc > 4 ? std::atoi(argv[4]) : 0;

    aero::Config config;
    config.nx = nx;
    config.ny = ny;
    config.viscosity = 0.02;
    config.threads = threads;
    config.left.kind = aero::EdgeKind::velocity;
    config.left.ux = 0.05;
    config.right.kind = aero::EdgeKind::pressure;
    config.bottom.kind = aero::EdgeKind::wall;
    config.top.kind = aero::EdgeKind::wall;
    aero::Solver solver(config);
    aero::Mask mask(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny), 0);
    aero::fill_circle(mask, nx, ny, {nx / 4.0, ny / 2.0}, ny / 10.0);
    solver.set_obstacles(mask);
    solver.initialize(1.0, 0.05, 0.0);
    solver.step(10);  // touch the memory first

    const auto start = std::chrono::steady_clock::now();
    solver.step(steps);
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    const double updates = static_cast<double>(solver.fluid_cells()) * steps;
    std::printf(
        "%d x %d cells, %d steps, %d threads: %.3f s, %.1f million cell updates per second\n",
        nx, ny, steps, threads, elapsed.count(), updates / elapsed.count() / 1e6
    );
    return solver.diverged() ? 1 : 0;
}
