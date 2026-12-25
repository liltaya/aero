"""Writes a run out for other tools: CSV, JSON and legacy VTK for ParaView."""

from __future__ import annotations

import csv
import io
import json

import numpy as np

from aero.service.runs import Run


def history_csv(run: Run) -> str:
    h = run.history()
    out = io.StringIO()
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(["step", "time_in_lengths_per_velocity", "drag_coefficient",
                     "lift_coefficient"])
    for row in zip(h["steps"], h["time"], h["drag"], h["lift"], strict=True):
        writer.writerow([row[0], f"{row[1]:.9g}", f"{row[2]:.9g}", f"{row[3]:.9g}"])
    return out.getvalue()


def run_json(run: Run) -> str:
    return json.dumps({"run": run.info(), "history": run.history()}, indent=2)


def fields_vtk(run: Run) -> bytes:
    """Binary structured-points file. Velocity is in units of the inlet velocity, pressure
    is the pressure coefficient, lengths are in units of the reference length."""
    solver, spec = run.scenario.solver, run.spec
    nx, ny, n, u = solver.nx, solver.ny, run.scenario.reference_cells, spec.velocity_lb
    ux, uy = solver.velocity_x() / u, solver.velocity_y() / u
    pressure = (solver.density() - 1.0) / 3.0 / (0.5 * u * u)
    vorticity = solver.vorticity() * n / u
    solid = solver.obstacles().astype(">f4")

    def block(a: np.ndarray) -> bytes:
        return a.astype(">f4").tobytes() + b"\n"

    head = (
        "# vtk DataFile Version 3.0\n"
        f"AERO run {run.id}, step {solver.steps}, Re {spec.reynolds:g}\n"
        "BINARY\nDATASET STRUCTURED_POINTS\n"
        f"DIMENSIONS {nx} {ny} 1\n"
        f"ORIGIN {0.5 / n:.9g} {0.5 / n:.9g} 0\n"
        f"SPACING {1 / n:.9g} {1 / n:.9g} 1\n"
        f"POINT_DATA {nx * ny}\n"
    ).encode()
    velocity = np.stack([ux, uy, np.zeros_like(ux)], axis=-1)
    parts = [head, b"VECTORS velocity float\n", block(velocity)]
    for name, values in (("pressure_coefficient", pressure), ("vorticity", vorticity),
                         ("solid", solid)):
        parts += [f"SCALARS {name} float 1\nLOOKUP_TABLE default\n".encode(), block(values)]
    return b"".join(parts)
