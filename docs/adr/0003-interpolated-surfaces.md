# ADR 3: Interpolated bounce-back on body surfaces

Status: accepted, December 2026

## Context

After the first validation the largest error left was geometric. A body was the set of
cells whose centres lie inside it, and its surface sat half-way along every link into
those cells. A circle of 20 cells was a 20-cell staircase, and the Re 100 benchmark
showed it: mean drag 5 % and lift amplitude 9 % too high at that resolution.

Three ways to place the surface where it is were considered.

| | Interpolated bounce-back (Bouzidi, Firdaouss, Lallemand 2001) | Multi-reflection rules (Ginzburg and d'Humières) | Immersed boundary with a force field |
|---|---|---|---|
| Needs per link | the share of the link in front of the surface | the same, plus more neighbours | nothing per link; marker points on the body |
| Accuracy | second order in space | designed for higher order and a wall position that does not depend on viscosity | first order near the surface in its simple form |
| Mass | not conserved exactly | not conserved exactly | conserved; the body leaks |
| Code | a dozen lines in the boundary path | several stencils and coefficients | a second discretisation next to the lattice |

## Decision

The linear interpolated rule of Bouzidi, Firdaouss and Lallemand. Geometry code
computes, for every link from a fluid cell into a body, where the link crosses the
true outline (`cut_circle`, `cut_polygon`). The solver stores these shares and, on such
links only, returns a value interpolated between the cell and its neighbour instead of
the plain reflected one. Every other link keeps the half-way rule, so a body whose
faces lie on cell faces, and every case validated before, is computed exactly as it was.

The momentum given to the body on a link is the population that left plus the one
that came back, which stays an exact balance for any share.

## Consequences

- A wall at any position carries a linear shear flow exactly, and a channel flow with
  second-order error (measured in `engine/tests/cut_test.cpp`).
- The position of the wall now depends slightly on the viscosity. The half-way rule
  with the magic parameter did not have this; the multi-reflection rules would remove
  it and are the next step if it matters.
- Mass is no longer conserved to rounding where cuts are used. In a closed periodic box
  with one cylinder the loss was five parts in ten thousand over 40 000 steps. A
  tunnel replaces it through its inlet and outlet.
- Bodies must be given as shapes, not only as masks, to profit. A mask painted by
  hand stays a staircase.
- Moving bodies are still not supported: the rule assumes a resting surface.
