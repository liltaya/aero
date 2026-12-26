# Architecture

One sentence: a C++ engine advances the flow, a Python module drives it, and everything
a user ever sees is read from the engine's fields.

    engine/        C++20 library, no dependencies besides OpenMP
      lattice.hpp    the nine velocities, weights, equilibrium
      solver.*       streaming, collision, boundaries, forces
      geometry.*     circle, polygon, NACA sections onto a cell mask; cuts at the outline
      scaling.*      physical units to lattice units, warnings
      tests/         GoogleTest: exact flows, conservation, boundaries
      benchmarks/    throughput in cell updates per second
    bindings/      pybind11 module aero._engine
    aero/          Python package: the engine's interface
      service/       tunnel scenarios, runs, storage, export, HTTP and WebSocket API
    web/           the page: React and TypeScript, built with Vite
    validation/    cases, reference data with sources, results as JSON
    tests/         pytest for the Python module
    docs/          method, decisions, generated validation page

## Engine

`Solver` owns two copies of the populations, stored direction by direction
(`f[direction][cell]`). A step reads from one copy and writes the other, then they swap.
Streaming and collision are fused: for every fluid cell the loop pulls the nine arriving
populations, takes density and velocity, relaxes, and writes the result.

Cells are sorted once, when the mask is set:

- interior cells have nine fluid neighbours and take the short path without any tests;
- boundary cells touch an edge or a solid and decide link by link where a population
  comes from;
- solid cells are skipped.

Rows are distributed over threads with a static schedule. No thread writes a cell that
another reads in the same step, so the fields are identical for any thread count. A test
compares one thread with two, bit for bit.

The engine never throws inside a step. A configuration that cannot run is refused in
the constructor. A run that becomes unphysical (speed at the speed of sound, a density
that is not positive, a value that is not finite) stops and sets `diverged`.

## Python module

`aero.Solver` wraps the engine one to one. Fields come back as copies shaped
`(ny, nx)`. `step` releases the interpreter lock, so a server can stream frames from
another thread while the solver runs.

## Service

`aero.service` is one FastAPI process. Each run owns a solver and a worker thread that
advances it ten steps at a time, records the force coefficients and, at most fifteen
times a second, copies the fields into a binary frame. Request handlers and the
WebSocket only read that frame and the history under a lock; they never touch the
solver while it steps. Experiments go into one SQLite file through the standard
library. Details: [service.md](service.md).

## Interface

`web/` is a single page in React and strict TypeScript with no other runtime
dependency. It keeps the description of the tunnel being edited, the state the service
reports, and the latest frame. Frames bypass React: they are decoded into typed arrays
and painted straight onto a canvas, so more than twenty megabytes a second at the default size do not pass through
component state. Three.js, a state library and a CSS framework from the original list
were left out because a plane section needs none of them. Details:
[interface.md](interface.md).

## What is not built yet

| Part | Planned shape | Depends on |
|---|---|---|
| 3D solver | D3Q19 with the same link-wise boundaries, validated on its own | 2D results holding up |
| Moving bodies | a wall-velocity term on cut links and fresh populations for uncovered cells | needs its own validation |

Nothing in this table exists in the repository. The readme lists the same gaps.

## Dependencies

Runtime: a C++20 compiler, OpenMP, Python 3.12 or newer, NumPy. Build: CMake,
pybind11, scikit-build-core. Tests: GoogleTest (fetched with a pinned hash), pytest.
Service: FastAPI, uvicorn, websockets; SQLite through the standard library. Figures:
matplotlib. Eigen and SQLAlchemy are not used by anything that exists and are not
installed.
