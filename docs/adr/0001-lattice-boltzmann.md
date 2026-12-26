# ADR 1: Lattice Boltzmann with two relaxation times

Status: accepted, December 2026

## Context

The project needs a flow solver that is correct first and interactive second. It has to
run on a laptop without a GPU, handle arbitrary obstacles drawn by a user, give lift and
drag, and be small enough that one person can read all of it and explain every line.

Three families were compared.

| | Projection method on a staggered grid | Vorticity and stream function | Lattice Boltzmann |
|---|---|---|---|
| Unknowns | velocity and pressure | vorticity and stream function | nine populations per cell |
| Hard part | a Poisson solve every step (multigrid or FFT) | boundary vorticity, pressure only afterwards | boundary rules, unit conversion |
| Obstacles | cut cells or immersed boundary | awkward for more than one body | a mask of solid cells |
| Extends to 3D | yes, Poisson solve dominates | no | yes, same code shape |
| Parallel | Poisson solver limits it | same | every cell independent |
| Incompressible | exactly | exactly | approximately, error grows with Mach number squared |

## Decision

Lattice Boltzmann on the D2Q9 lattice, with the two-relaxation-time collision operator
and the magic parameter fixed at 3/16.

- One explicit, local update per cell. No linear solver, no library dependency.
- Obstacles are a mask. An aerofoil, a car outline or an imported polygon all go through
  the same code path, which is what an interactive wind tunnel needs.
- With a single relaxation time the position of a bounce-back wall depends on the
  viscosity. With two and the product of the two rates fixed, a flat wall sits exactly
  half-way between cells for every viscosity. The Poiseuille case shows this: the error
  is at rounding level with 3/16 and at 0.5 % on 8 cells with 1/4.
- The same structure carries to D3Q19 for the later 3D phase.

## Consequences

- The flow is weakly compressible. Velocities in lattice units have to stay well below
  the speed of sound (0.577). The engine warns above 0.1 and refuses nothing silently.
- The time step is tied to the grid. Halving the cell at the same lattice velocity
  doubles the number of steps.
- Curved bodies are staircases unless their outline is given. Forces then converge with
  first order in the cell size. [ADR 3](0003-interpolated-surfaces.md) adds an
  interpolated rule for known outlines.
- High Reynolds numbers push the relaxation time towards 1/2, where the scheme loses
  stability. There is no turbulence model. This is stated in the interface, not hidden.
- Eigen, listed in the brief, is not needed: there is no linear algebra in the method.
