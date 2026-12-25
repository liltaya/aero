# The numerical method

All quantities here are in lattice units: one cell, one time step, mean density one.
[Units](#units) says how they map to metres and seconds.

## What is solved

The solver advances nine populations `f_i` per cell. Each belongs to one velocity
`c_i` of the D2Q9 set: rest, four axis directions, four diagonals, with weights 4/9,
1/9 and 1/36. Density and velocity are sums over them:

    rho = sum f_i            rho u = sum f_i c_i + F / 2

One step is a streaming move followed by a collision:

    f_i(x, t + 1) = f_i*(x - c_i, t)

In the limit of small Mach number and small cells this reproduces the incompressible
Navier-Stokes equations with pressure `p = rho / 3` and kinematic viscosity
`nu = (tau_plus - 1/2) / 3` (Krüger et al. 2017, chapter 4).

## Collision

Each pair of opposite directions is split into an even part and an odd part:

    f_plus = (f_i + f_opposite) / 2      f_minus = (f_i - f_opposite) / 2

and likewise the equilibrium

    f_eq_i = w_i rho (1 + 3 c_i.u + 4.5 (c_i.u)^2 - 1.5 u.u)

The even part relaxes with rate `1 / tau_plus`, which sets the viscosity. The odd part
relaxes with `1 / tau_minus`, chosen so that

    (tau_plus - 1/2) (tau_minus - 1/2) = 3/16

(Ginzburg, Verhaeghe and d'Humières 2008). With this value a straight bounce-back wall
lies exactly half-way between the last fluid cell and the first solid one, whatever
the viscosity. A body force enters through the source term of Guo, Zheng and Shi
(2002), split into even and odd parts the same way.

## Boundaries

All boundary rules act on single links, which is what makes them work on any mask.

| Edge or surface | Rule | What it fixes |
|---|---|---|
| Solid cell, resting wall | half-way bounce-back: the population that leaves comes back reversed | zero velocity half a cell beyond the fluid cell |
| Moving wall, inlet | bounce-back plus `6 w_i rho c_i.u_wall` | the wall velocity at the same place |
| Pressure outlet | anti-bounce-back with the velocity extrapolated from the two nearest cells | the density, and zero shear stress |
| Periodic | populations re-enter on the other side | nothing |

Every edge of the domain sits half a cell outside the outermost cell centres, so a
channel of `ny` cells is exactly `ny` wide.

A diagonal link in a corner cell can cross two edges. Walls and inlets take priority
over an outlet. Between two walls the corner moves with the tangential velocity of
each, which keeps the mass of a closed box with a sliding lid constant to rounding.

## Force on a body

Each link that bounces back from a solid cell hands twice its momentum to that cell.
The sum over all such links in a step is the force on the bodies (momentum exchange,
Ladd 1994). It includes pressure and friction and needs no stress interpolation.
Tested by a balance: in a periodic box driven by a body force, the drag on the only
obstacle equals the total force put in, to six digits.

## Units

A flow is given by a length `L`, a velocity `U` and a viscosity. Choosing `N` cells
per `L` and a lattice velocity `u_lb` fixes everything else:

    cell = L / N      step = u_lb cell / U      nu_lb = u_lb N / Re

`u_lb` is a numerical parameter. It sets the Mach number `u_lb sqrt(3)` and therefore
the compressibility error, and it sets how many steps a second of flow costs.

## Assumptions and limits

| Assumption | Where it breaks | What the engine does |
|---|---|---|
| Low Mach number | lattice velocity above about 0.1: density varies by more than 1.5 % | warning from `check`, run continues |
| Resolved flow | cell Reynolds number above about 20, or `tau_plus` within 0.005 of 1/2 | warning; a run that blows up stops and sets `diverged` |
| Laminar or transitional | no turbulence model exists; 2D flow has no vortex stretching | warning above Re 1000; results are not called turbulent |
| Staircase bodies | curved surfaces are accurate to about one cell | stated with every force result |
| Outlet far from the body | the outlet is free of shear stress and disturbs a developed profile within a few cells; it reflects part of a vortex that crosses it | documented; the test measures away from the outlet |
| Isothermal, single phase, constant viscosity | everything else | not offered |

## References

- T. Krüger, H. Kusumaatmaja, A. Kuzmin, O. Shardt, G. Silva, E. M. Viggen, *The
  Lattice Boltzmann Method: Principles and Practice*, Springer, 2017.
- I. Ginzburg, F. Verhaeghe, D. d'Humières, Two-relaxation-time lattice Boltzmann
  scheme: about parametrization, velocity, pressure and mixed boundary conditions,
  *Communications in Computational Physics* 3(2), 427-478, 2008.
- Z. Guo, C. Zheng, B. Shi, Discrete lattice effects on the forcing term in the lattice
  Boltzmann method, *Physical Review E* 65, 046308, 2002.
- A. J. C. Ladd, Numerical simulations of particulate suspensions via a discretized
  Boltzmann equation. Part 1. Theoretical foundation, *Journal of Fluid Mechanics* 271,
  285-309, 1994.
