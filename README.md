# AERO

An interactive laboratory for incompressible flow. Its base is a two-dimensional lattice
Boltzmann solver in C++20 that is checked against exact solutions and published
benchmarks before anything is drawn on top of it.

![Computed vorticity behind a cylinder at Re = 100](docs/figures/cylinder-wake-vorticity.png)

The picture is a field from the solver: the end of the Re = 100 benchmark run in
[docs/validation.md](docs/validation.md).

## State

The solver and its evidence are in place, and a local service runs it as a wind
tunnel. There is no graphical interface yet.

| Exists and is tested | Does not exist yet |
|---|---|
| 2D solver (D2Q9, two relaxation times), OpenMP | graphical interface |
| walls, moving walls, velocity inlet, pressure outlet, periodic edges | 3D solver |
| obstacles from a mask: circle, polygon, NACA four-digit sections | STL and OBJ import |
| lift and drag by momentum exchange | curved boundaries of second order |
| conversion from physical to lattice units with warnings | parameter sweeps |
| Python module `aero` | turbulence model (none is planned) |
| six validation cases with stored results | |
| service: tunnel runs, live field stream, CSV, JSON and VTK export, saved experiments | |

## Results

All numbers come from `validation/results`, written by `python validation/run.py`.
The full tables, sources and commands are in [docs/validation.md](docs/validation.md).

| Case | Reference | Measured |
|---|---|---|
| Couette and Poiseuille flow | exact | error at rounding level (below 1e-10) |
| Taylor-Green vortex, 32 to 256 cells | exact | observed order 2.04, 2.01, 2.00 |
| Lid-driven cavity, Re 100 | Ghia, Ghia and Shin (1982) | within 0.005 U at all 17 points from 64 cells on |
| Cylinder, Re 20, 40 cells per diameter | Schäfer and Turek (1996) | drag +1.6 %, pressure difference -0.2 % |
| Cylinder, Re 100, 40 cells per diameter | Schäfer and Turek (1996) | Strouhal number -0.4 %, mean drag +1.9 %, lift amplitude +1.8 % |

At 20 cells per diameter the Re 100 errors are larger: mean drag +5.1 %, lift
amplitude +9 %. Bodies are staircases of cells, and the forces show it.

Throughput on the machine that produced these results (Intel Xeon at 2.3 GHz, two
cores, GCC 13.3, `-O3`): 24.9 million cell updates per second on one thread and 32.1
on two for 1024 x 512 cells (`build/engine/aero_benchmark 1024 512 200 <threads>`).

## Limits

- Weakly compressible: lattice velocities above 0.1 are warned about.
- No turbulence model. A 2D flow at high Reynolds number is not a model of a real one.
- Round bodies are accurate to about one cell.
- The outlet fixes the pressure and is free of shear stress. It needs distance from
  the body and disturbs a developed profile in its last cells.
- Not for design decisions. This is a teaching and research tool.

More in [docs/numerical-methods/lattice-boltzmann.md](docs/numerical-methods/lattice-boltzmann.md).

## Build and run

Needs a C++20 compiler with OpenMP, CMake 3.24 or newer and Python 3.12 or newer.

    cmake -S . -B build
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure     # 27 engine tests

    python -m venv .venv && . .venv/bin/activate
    pip install -e ".[dev,service]"
    pytest                                         # 23 tests: Python module and service
    python validation/run.py list
    python validation/run.py couette poiseuille taylor-green    # under a minute
    python validation/run.py all                   # about 50 minutes on two cores
    python validation/report.py                    # rebuilds docs/validation.md

## The tunnel service

    python -m aero.service                         # http://127.0.0.1:8000

It builds a tunnel around a body (cylinder, square, plate, NACA section, car outline or
a polygon), advances it in a background thread, streams the fields over a WebSocket and
stores experiments in SQLite. Endpoints and the frame layout: [docs/service.md](docs/service.md).

## A first flow

```python
import numpy as np
import aero

c = aero.Config()
c.nx, c.ny, c.viscosity = 400, 100, 0.02
c.left.kind = aero.EdgeKind.velocity
c.left.ux = 0.05
c.right.kind = aero.EdgeKind.pressure
c.bottom.kind = c.top.kind = aero.EdgeKind.wall

solver = aero.Solver(c)
solver.set_obstacles(aero.fill_circle(np.zeros((100, 400), np.uint8), 80, 50, 10))
solver.initialize(1.0, 0.05, 0.0)
solver.step(20000)

fx, fy = solver.force
print("drag coefficient", 2 * fx / (0.05**2 * 20), "diverged:", solver.diverged)
vorticity = solver.vorticity()          # shape (ny, nx)
```

## Documents

- [Plan, phases and risks](docs/plan.md)
- [Architecture](docs/architecture.md)
- [The numerical method, its assumptions and limits](docs/numerical-methods/lattice-boltzmann.md)
- [Validation](docs/validation.md)
- [The service and its API](docs/service.md)
- Decisions: [lattice Boltzmann](docs/adr/0001-lattice-boltzmann.md),
  [2D first](docs/adr/0002-two-dimensions-first.md)

## License

MIT, see [LICENSE](LICENSE).
