"""AERO: a two-dimensional lattice Boltzmann flow solver with validation cases."""

from aero._engine import (
    Config,
    Edge,
    EdgeKind,
    Scales,
    Solver,
    check,
    cut_circle,
    cut_polygon,
    fill_circle,
    fill_polygon,
    naca4,
    place,
    polygon_area,
    rectangle,
    scale,
)

__all__ = [
    "Config",
    "Edge",
    "EdgeKind",
    "Scales",
    "Solver",
    "check",
    "cut_circle",
    "cut_polygon",
    "fill_circle",
    "fill_polygon",
    "naca4",
    "place",
    "polygon_area",
    "rectangle",
    "scale",
]
__version__ = "0.2.0"
