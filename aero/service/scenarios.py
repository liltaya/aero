"""Turns a tunnel description into a solver and the numbers needed to read its output.

The tunnel is a plane section. Air enters on the left with a uniform velocity and leaves
through a pressure outlet on the right. The floor and the ceiling move with the stream,
like the belt of a moving-ground tunnel, so no boundary layer grows on them.
"""

from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Literal

import numpy as np
from pydantic import BaseModel, Field, model_validator

import aero

MAX_CELLS = 400_000

# Outline of a generic notchback car in units of its height, nose at x = 0, wheels left
# out. Drawn for this project; it is not the section of any real vehicle.
VEHICLE = [
    (0.00, 0.10), (0.05, 0.42), (0.55, 0.52), (0.95, 0.98), (1.85, 1.00), (2.35, 0.62),
    (2.95, 0.58), (3.00, 0.12), (2.90, 0.00), (0.10, 0.00),
]

FLUIDS = {
    "air": {"viscosity": 1.5e-5, "density": 1.2, "label": "air at 20 °C"},
    "water": {"viscosity": 1.0e-6, "density": 998.0, "label": "water at 20 °C"},
}


class Body(BaseModel):
    kind: Literal["cylinder", "square", "plate", "aerofoil", "vehicle", "polygon"] = "cylinder"
    naca: str = Field("0012", pattern=r"^\d{4}$", description="four digits, for the aerofoil")
    angle: float = Field(0.0, ge=-30.0, le=30.0, description="angle of attack in degrees")
    points: list[tuple[float, float]] | None = Field(
        None, max_length=400, description="outline in units of the reference length"
    )


class Spec(BaseModel):
    """Everything that defines a run. Two runs with the same spec give the same fields."""

    body: Body = Body()
    reynolds: float = Field(150.0, gt=0.0, le=20_000.0)
    cells: int = Field(24, ge=8, le=96, description="cells per reference length")
    velocity_lb: float = Field(0.08, gt=0.0, lt=0.3, description="inlet velocity, cells per step")
    upstream: float = Field(5.0, ge=2.0, le=20.0, description="reference lengths before the body")
    downstream: float = Field(15.0, ge=4.0, le=60.0)
    height: float = Field(8.0, ge=3.0, le=30.0, description="tunnel height in reference lengths")
    disturbance: float = Field(
        0.02, ge=0.0, le=0.1,
        description="speed of a weak vortex placed behind the body in the initial field, as a "
                    "share of the inlet velocity; lets a symmetric wake start to shed "
                    "without waiting for rounding errors to grow",
    )
    ramp: float | None = Field(
        None, ge=0.0, le=300.0,
        description="time over which the inlet and the moving walls speed up from rest, in "
                    "reference lengths per inlet velocity; 0 starts at full speed, null "
                    "chooses two periods of the tunnel's lowest acoustic mode",
    )
    surface: Literal["interpolated", "staircase"] = Field(
        "interpolated",
        description="interpolated: links into the body are cut at its true outline; "
                    "staircase: the body is the set of its cells",
    )
    length_m: float = Field(0.1, gt=0.0, le=100.0, description="reference length in metres")
    fluid: Literal["air", "water"] = "air"
    threads: int = Field(0, ge=0, le=64)

    @model_validator(mode="after")
    def fits(self) -> Spec:
        nx, ny = grid(self)
        if nx * ny > MAX_CELLS:
            raise ValueError(
                f"the grid would have {nx} x {ny} = {nx * ny} cells; the limit is {MAX_CELLS}. "
                "Use fewer cells per length or a smaller tunnel."
            )
        if self.body.kind == "polygon" and not self.body.points:
            raise ValueError("a polygon body needs its points")
        return self


@dataclass
class Scenario:
    solver: aero.Solver
    mask: np.ndarray
    reference_cells: float      # the length that Reynolds number and coefficients refer to
    reference_name: str
    coefficient: float          # force in lattice units times this is a coefficient
    scales: aero.Scales
    warnings: list[dict]
    blockage: float
    ramp_steps: int             # the inlet reaches full speed after this many steps


def grid(spec: Spec) -> tuple[int, int]:
    length = body_length(spec.body)
    nx = round(spec.cells * (spec.upstream + length + spec.downstream))
    return nx, round(spec.cells * spec.height)


def body_length(body: Body) -> float:
    """Streamwise extent in reference lengths."""
    if body.kind == "vehicle":
        return 3.0
    if body.kind == "plate":
        return 0.125
    if body.kind == "polygon" and body.points:
        xs = [p[0] for p in body.points]
        return max(xs) - min(xs)
    return 1.0


def outline(body: Body, n: int, x0: float, mid: float) -> tuple[np.ndarray | None, str]:
    """Outline in cells with its leading edge at x0, and the name of the reference length."""
    if body.kind == "cylinder":
        return None, "diameter"
    if body.kind == "square":
        return aero.rectangle(x0 + n / 2, mid, n, n), "side"
    if body.kind == "plate":
        return aero.rectangle(x0 + n / 16, mid, n / 8, n), "height"
    if body.kind == "aerofoil":
        camber, position, thickness = (int(body.naca[0]) / 100, int(body.naca[1]) / 10,
                                       int(body.naca[2:]) / 100)
        if thickness == 0 or (camber > 0) != (position > 0):
            raise ValueError(f"NACA {body.naca} is not a four-digit section")
        points = aero.naca4(camber, position, thickness, float(n), 120) + [x0, mid]
        quarter_chord = (x0 + n / 4, mid)
        return aero.place(points, math.radians(body.angle), *quarter_chord, 0.0, 0.0), "chord"
    if body.kind == "vehicle":
        # 0.15 heights above the moving floor.
        return np.array(VEHICLE) * n + [x0, 0.15 * n], "height"
    points = np.array(body.points, dtype=float)
    if points.ndim != 2 or points.shape[0] < 3 or not np.isfinite(points).all():
        raise ValueError("a polygon needs at least three finite points")
    points = points - [points[:, 0].min(), 0.5 * (points[:, 1].min() + points[:, 1].max())]
    points = points * n + [x0, mid]
    pivot = points.mean(axis=0)
    return aero.place(points, math.radians(body.angle), *pivot, 0.0, 0.0), "unit of the outline"


def build(spec: Spec) -> Scenario:
    """Raises ValueError with a message for the user when the tunnel cannot be built."""
    n = spec.cells
    nx, ny = grid(spec)
    u = spec.velocity_lb
    x0, mid = spec.upstream * n, ny / 2

    mask = np.zeros((ny, nx), np.uint8)
    points, reference_name = outline(spec.body, n, x0, mid)
    if points is None:
        mask = aero.fill_circle(mask, x0 + n / 2, mid, n / 2)
    else:
        if (points[:, 1].min() < 1 or points[:, 1].max() > ny - 1
                or points[:, 0].min() < 1 or points[:, 0].max() > nx - 1):
            raise ValueError("the body does not fit into the tunnel; make the tunnel larger")
        mask = aero.fill_polygon(mask, points)
    solid = int(mask.sum())
    if solid < 12:
        raise ValueError(
            f"the body covers only {solid} cells and cannot be resolved; use more cells per "
            "length or a thicker shape"
        )
    frontal = int(mask.any(axis=1).sum())

    c = aero.Config()
    c.nx, c.ny = nx, ny
    c.viscosity = u * n / spec.reynolds
    c.threads = spec.threads
    c.left.kind = aero.EdgeKind.velocity
    c.left.ux = u
    c.right.kind = aero.EdgeKind.pressure
    c.bottom.kind = c.top.kind = aero.EdgeKind.wall
    c.bottom.ux = c.top.ux = u      # walls that move with the stream
    solver = aero.Solver(c)
    solver.set_obstacles(mask)
    if spec.surface == "interpolated":
        if points is None:
            solver.set_cuts(aero.cut_circle(mask, x0 + n / 2, mid, n / 2))
        else:
            solver.set_cuts(aero.cut_polygon(mask, points))

    # A sudden start sends pressure waves through the tunnel that are many times the
    # dynamic pressure and are reflected by the inlet and the outlet for a long time. So
    # the fluid starts at rest and the inlet speeds up along half a cosine. Between a
    # fixed-velocity and a fixed-pressure end the lowest mode has the period
    # 4 nx / c_s; a ramp of two such periods leaves it unexcited.
    auto = 8.0 * math.sqrt(3.0) * nx
    ramp_steps = round(auto if spec.ramp is None else spec.ramp * n / u)
    start = 0.0 if ramp_steps > 0 else u
    solver.edge_scale = 0.0 if ramp_steps > 0 else 1.0

    # A weak vortex behind the body. It is free of divergence, so it makes no sound.
    y, x = np.mgrid[0:ny, 0:nx] + 0.5
    sigma = 0.5 * n
    dx, dy = x - (x0 + (body_length(spec.body) + 1.5) * n), y - mid
    swirl = spec.disturbance * u * math.exp(0.5) * np.exp(-(dx**2 + dy**2) / (2 * sigma**2))
    solver.initialize_fields(np.ones((ny, nx)), start - swirl * dy / sigma, swirl * dx / sigma)

    fluid = FLUIDS[spec.fluid]
    velocity = spec.reynolds * fluid["viscosity"] / spec.length_m
    scales = aero.scale(spec.length_m, velocity, fluid["viscosity"], fluid["density"], n, u)
    warnings = [{"code": code, "text": text} for code, text in aero.check(scales)]
    blockage = frontal / ny
    if blockage > 0.2:
        warnings.append({"code": "blockage",
                         "text": f"The body fills {blockage:.0%} of the tunnel height. The "
                                 "walls speed the flow up around it and raise the forces."})
    if frontal < 6:
        warnings.append({"code": "thin-body",
                         "text": f"The body is {frontal} cells thick. Its forces are rough "
                                 "at this resolution; use more cells per length."})
    if spec.downstream < 8:
        warnings.append({"code": "short-outlet",
                         "text": "The outlet is closer than 8 lengths. It reflects part of "
                                 "the wake, which shows in the forces."})
    return Scenario(solver, mask, float(n), reference_name, 2.0 / (u * u * n), scales,
                    warnings, blockage, ramp_steps)
