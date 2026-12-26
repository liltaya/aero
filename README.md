# AERO

An interactive laboratory for incompressible flow. Its base is a two-dimensional lattice
Boltzmann solver in C++20 that is checked against exact solutions and published
benchmarks before anything is drawn on top of it.

![Computed vorticity behind a cylinder at Re = 100](docs/figures/cylinder-wake-vorticity.png)

The picture is a field from the solver: the end of the Re = 100 benchmark run in
[docs/validation.md](docs/validation.md).

## State

The solver, a local service and a first interface are in place: a plane wind tunnel
in the browser, fed only by computed fields.

![The interface with a cylinder at Re = 150](docs/figures/interface.png)

This is a screenshot taken by the end-to-end test of the running program.

| Exists and is tested | Does not exist yet |
|---|---|
| 2D solver (D2Q9, two relaxation times), OpenMP | 3D solver |
| walls, moving walls, velocity inlet, pressure outlet, periodic edges | STL and OBJ import |
| obstacles from a mask: circle, polygon, NACA four-digit sections | moving bodies |
| surfaces between cell centres by interpolated bounce-back | |
| lift and drag by momentum exchange | turbulence model (none is planned) |
| conversion from physical to lattice units with warnings | |
| Python module `aero` | |
| six validation cases with stored results | |
| service: tunnel runs, live field stream, CSV, JSON and VTK export, saved experiments | |
| interface: tunnel view, parameters, measurements, force history, comparison of saved runs | |
| sweeps over Reynolds number, angle of attack, resolution or lattice velocity | |

## Results

All numbers come from `validation/results`, written by `python validation/run.py`.
The full tables, sources and commands are in [docs/validation.md](docs/validation.md).

| Case | Reference | Measured |
|---|---|---|
| Couette and Poiseuille flow | exact | error at rounding level (below 1e-10) |
| Taylor-Green vortex, 32 to 256 cells | exact | observed order 2.04, 2.01, 2.00 |
| Lid-driven cavity, Re 100 | Ghia, Ghia and Shin (1982) | within 0.005 U at all 17 points from 64 cells on |
| Cylinder, Re 20, 40 cells per diameter | Schäfer and Turek (1996) | drag +0.9 %, pressure difference -0.5 % |
| Cylinder, Re 100, 40 cells per diameter | Schäfer and Turek (1996) | Strouhal number -0.1 %, mean drag +1.2 %, lift amplitude +0.5 % |

The cylinder rows use the interpolated surface. At 20 cells per diameter the Re 100
errors are mean drag +3.8 % and lift amplitude +1.7 %. With the cylinder as a staircase
of cells they were +5.1 % and +9.2 %; the validation page lists both.

Throughput on the machine that produced these results (Intel Xeon at 2.3 GHz, two
cores, GCC 13.3, `-O3`): 24.9 million cell updates per second on one thread and 32.1
on two for 1024 x 512 cells (`build/engine/aero_benchmark 1024 512 200 <threads>`).

## Limits

- Weakly compressible: lattice velocities above 0.1 are warned about.
- No turbulence model. A 2D flow at high Reynolds number is not a model of a real one.
- A body given as a shape has its surface where the outline is, to second order, at the
  price of mass that is no longer conserved exactly. A body given only as a mask is
  accurate to about one cell. Bodies do not move.
- The outlet fixes the pressure and is free of shear stress. It needs distance from
  the body and disturbs a developed profile in its last cells.
- Not for design decisions. This is a teaching and research tool.

More in [docs/numerical-methods/lattice-boltzmann.md](docs/numerical-methods/lattice-boltzmann.md).

## Build and run

Needs a C++20 compiler with OpenMP, CMake 3.24 or newer and Python 3.12 or newer.

    cmake -S . -B build
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure     # 35 engine tests

    python -m venv .venv && . .venv/bin/activate
    pip install -e ".[dev,service]"
    pytest                                         # 29 tests: Python module and service
    python validation/run.py list
    python validation/run.py couette poiseuille taylor-green    # under a minute
    python validation/run.py all                   # about 50 minutes on two cores
    python validation/report.py                    # rebuilds docs/validation.md

## The laboratory

    cd web && npm ci && npm run build && cd ..     # once, needs Node 22
    python -m aero.service                         # open http://127.0.0.1:8000

The service builds a tunnel around a body (cylinder, square, plate, NACA section or a
car outline), advances it in a background thread, streams the fields to the page and
stores experiments in SQLite. It listens on the loopback address only.

- [The interface](docs/interface.md): what is drawn and what is not
- [The service](docs/service.md): endpoints, frame layout, start-up, limits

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
- [The interface](docs/interface.md)
- Decisions: [lattice Boltzmann](docs/adr/0001-lattice-boltzmann.md),
  [2D first](docs/adr/0002-two-dimensions-first.md),
  [interpolated surfaces](docs/adr/0003-interpolated-surfaces.md)

## License

MIT, see [LICENSE](LICENSE).
