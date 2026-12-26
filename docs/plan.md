# Plan

## Scope

A laboratory for incompressible flow that a student can read end to end: a solver that
is checked against published cases, and an interface that shows what the solver
computed and nothing else.

In scope: 2D laminar and transitional flow around arbitrary obstacles, forces, unit
handling, validation, experiments and export, an interactive view. Later and only if
the 2D base holds: 3D.

Out of scope: turbulence modelling, compressible flow, heat transfer, free surfaces,
anything that claims industrial accuracy.

## Phases

| Phase | Content | State |
|---|---|---|
| 1 | Environment, method choice, structure | done: [ADR 1](adr/0001-lattice-boltzmann.md), [ADR 2](adr/0002-two-dimensions-first.md) |
| 2 | 2D engine, tests, Python module, validation | done: [validation](validation.md) |
| 3 | Service: runs, streaming, storage, export (CSV, JSON, VTK) | done: [service](service.md) |
| 4 | Interface: tunnel view, parameters, metrics, timeline | done for 2D: [interface](interface.md) |
| 5 | 3D solver, if phase 2 holds up under review | not started |
| 6 | Parameter sweeps, side-by-side comparison | done: sweeps over one parameter, saved runs laid over the current one; fields are not compared side by side |
| 7 | Performance work, measured and published with hardware | first measurement only |
| 8 | Release: documentation, containers, CI on the repository | CI runs on every push (GCC, Clang, sanitizers, Python module, exact-solution cases); the rest not started |
| 9 | Review by someone who did not write it | not started |

## Validation plan

A case counts when its reference has a citable source, its command is in the
repository, and its result file was written by that command.

| Case | What it checks | Reference |
|---|---|---|
| Couette | moving wall, wall position | exact |
| Poiseuille | body force, wall position, the magic parameter | exact |
| Taylor-Green | viscosity, order of convergence, mass | exact |
| Lid-driven cavity | recirculating flow with corners | Ghia, Ghia and Shin (1982) |
| Cylinder, Re 20 | inlet, outlet, drag, pressure | Schäfer and Turek (1996) |
| Cylinder, Re 100 | unsteady flow, shedding frequency | Schäfer and Turek (1996) |

## Risks

| Risk | Effect | Handling |
|---|---|---|
| Body surfaces limit force accuracy | drag off by percent at coarse grids | interpolated surfaces for known outlines ([ADR 3](adr/0003-interpolated-surfaces.md)); errors published per grid for both |
| Outlet reflects vortices | forces disturbed when the wake reaches the outlet | long domains in validation; limitation stated |
| Users ask for Reynolds numbers the grid cannot carry | divergence or plausible-looking wrong fields | warnings from `check`, divergence flag, no silent clamping |
| 3D cost on a laptop | interactive 3D may not be reachable on CPU | measure before promising; 3D stays optional |
| Interface shows more than was computed | decorative flow mistaken for results | every drawn field is read from the solver; tracers labelled as visualization |
| Benchmarks quoted from memory | wrong reference values | every reference file names its source; values without one are not used |
