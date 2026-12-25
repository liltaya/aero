# ADR 2: A validated 2D solver before anything else

Status: accepted, December 2026

## Context

The brief describes a 3D wind tunnel with a web interface, experiments and exports. It
also says to start with a validated two-dimensional solver and to move to 3D only after
that passes. A 3D grid of 200 x 100 x 100 cells with 19 populations needs about 600 MB
and, at the throughput measured for the 2D solver on two cores, around 0.1 s per step.

## Decision

The order of work is fixed:

1. 2D engine, tests, Python module, validation against published cases.
2. Service and interface on top of the 2D engine, showing only computed fields.
3. 3D only if step 1 holds up, on D3Q19 with the same boundary rules, and validated
   separately before any 3D result is shown.

The interface may draw a 3D scene, but any field it colours comes from the solver that
produced it. A 2D solution is shown as a 2D slice and labelled as one.

## Consequences

- For some time the "wind tunnel" is a plane. The readme says so.
- Bodies named in the brief that only make sense in 3D (sphere, Ahmed body) wait for
  step 3. Their 2D sections (circle, vehicle outline) are available earlier and are
  named as sections.
