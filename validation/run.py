"""Runs the validation cases and writes what was measured to validation/results.

    python validation/run.py list
    python validation/run.py couette poiseuille taylor-green
    python validation/run.py all            # about half an hour on two cores

Every number in validation/results comes from a run of this file. Nothing is typed in.
"""

from __future__ import annotations

import argparse
import json
import math
import platform
import subprocess
import sys
import time
from pathlib import Path

import numpy as np

import aero

HERE = Path(__file__).parent
RESULTS = HERE / "results"
REFERENCES = HERE / "references"
WALL, VELOCITY, PRESSURE = aero.EdgeKind.wall, aero.EdgeKind.velocity, aero.EdgeKind.pressure


def environment() -> dict:
    cpu = "unknown"
    try:
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                cpu = line.split(":", 1)[1].strip()
                break
    except OSError:
        cpu = platform.processor() or "unknown"
    try:
        compiler = subprocess.run(
            ["c++", "--version"], capture_output=True, text=True, check=False
        ).stdout.splitlines()[0]
    except (OSError, IndexError):
        compiler = "unknown"
    import os

    return {
        "cpu": cpu,
        "logical_cores": os.cpu_count(),
        "compiler": compiler,
        "python": platform.python_version(),
        "aero": aero.__version__,
    }


def save(name: str, result: dict, started: float) -> None:
    result = {
        "case": name,
        "command": f"python validation/run.py {name}",
        "wall_time_s": round(time.perf_counter() - started, 1),
        "environment": environment(),
        **result,
    }
    RESULTS.mkdir(exist_ok=True)
    (RESULTS / f"{name}.json").write_text(json.dumps(result, indent=2) + "\n")
    shown = {k: v for k, v in result.items() if k not in ("environment", "series")}
    print(json.dumps(shown, indent=2))


def channel(nx: int, ny: int, viscosity: float) -> aero.Config:
    c = aero.Config()
    c.nx, c.ny, c.viscosity = nx, ny, viscosity
    c.bottom.kind = c.top.kind = WALL
    return c


# --- flows with an exact solution -----------------------------------------------------


def couette() -> dict:
    """Shear flow between a resting and a sliding wall: u(y) = U y / H."""
    rows = []
    for ny in (8, 16, 32):
        lid, viscosity = 0.05, 0.1
        c = channel(4, ny, viscosity)
        c.top.ux = lid
        s = aero.Solver(c)
        s.step(int(12 * ny * ny / viscosity))
        exact = lid * (np.arange(ny) + 0.5) / ny
        rows.append({"cells": ny, "steps": s.steps,
                     "max_error_over_U": float(np.abs(s.velocity_x()[:, 1] - exact).max() / lid)})
    return {"exact": "u(y) = U y / H between half-way walls", "runs": rows,
            "passed": all(r["max_error_over_U"] < 1e-10 for r in rows),
            "criterion": "largest error below 1e-10 of the wall velocity on every grid"}


def poiseuille() -> dict:
    """Channel flow driven by a body force: u(y) = F y (H - y) / (2 nu)."""
    rows = []
    for magic, label in ((3 / 16, "3/16"), (1 / 4, "1/4")):
        for ny in (8, 16, 32):
            viscosity, force = 0.1, 1e-6
            c = channel(4, ny, viscosity)
            c.force_x, c.magic = force, magic
            s = aero.Solver(c)
            s.step(int(12 * ny * ny / viscosity))
            y = np.arange(ny) + 0.5
            exact = force / (2 * viscosity) * y * (ny - y)
            rows.append({"magic": label, "cells": ny, "steps": s.steps,
                         "max_error_over_peak": float(np.abs(s.velocity_x()[:, 1] - exact).max()
                                                      / exact.max())})
    ours = [r for r in rows if r["magic"] == "3/16"]
    other = [r for r in rows if r["magic"] == "1/4"]
    return {"exact": "u(y) = F y (H - y) / (2 nu) between half-way walls", "runs": rows,
            "order_with_magic_1_4": math.log2(other[1]["max_error_over_peak"]
                                              / other[2]["max_error_over_peak"]),
            "passed": all(r["max_error_over_peak"] < 1e-9 for r in ours),
            "criterion": "with magic 3/16 the error is below 1e-9 of the peak on every grid; "
                         "the runs with 1/4 show what the parameter does"}


def taylor_green() -> dict:
    """Decaying vortex array in a periodic box, refined at a fixed physical time."""
    viscosity, rows = 0.02, []
    for n in (32, 64, 128, 256):
        amplitude = 0.04 * 32 / n
        steps = 400 * (n // 32) ** 2
        k = 2 * math.pi / n
        c = aero.Config()
        c.nx = c.ny = n
        c.viscosity = viscosity
        s = aero.Solver(c)
        x, y = np.meshgrid(k * (np.arange(n) + 0.5), k * (np.arange(n) + 0.5))

        def field(t: float, amplitude: float = amplitude, k: float = k,
                  x: np.ndarray = x, y: np.ndarray = y):
            decay = math.exp(-2 * viscosity * k * k * t)
            u = -amplitude * decay * np.cos(x) * np.sin(y)
            v = amplitude * decay * np.sin(x) * np.cos(y)
            p = -0.25 * amplitude**2 * decay**2 * (np.cos(2 * x) + np.cos(2 * y))
            return u, v, 1 + 3 * p

        u0, v0, rho0 = field(0)
        s.initialize_fields(rho0, u0, v0)
        mass = s.mass()
        s.step(steps)
        u, v, _ = field(steps)
        error = math.sqrt(((s.velocity_x() - u) ** 2 + (s.velocity_y() - v) ** 2).sum()
                          / (u**2 + v**2).sum())
        rows.append({"cells": n, "steps": steps, "relative_l2_error": error,
                     "decay_of_amplitude": math.exp(-2 * viscosity * k * k * steps),
                     "relative_mass_change": s.mass() / mass - 1})
    orders = [math.log2(a["relative_l2_error"] / b["relative_l2_error"])
              for a, b in zip(rows, rows[1:], strict=False)]
    return {"exact": "u = -A cos(kx) sin(ky) exp(-2 nu k^2 t), "
                     "v = A sin(kx) cos(ky) exp(-2 nu k^2 t)",
            "scaling": "diffusive: velocity falls with 1/N, steps grow with N^2",
            "runs": rows, "observed_orders": orders,
            "passed": all(1.8 < o < 2.2 for o in orders),
            "criterion": "observed order between 1.8 and 2.2 for every doubling"}


# --- lid-driven cavity ----------------------------------------------------------------


def cavity(grids: tuple[int, ...] = (32, 64, 128, 256), lid: float = 0.1) -> dict:
    """Square cavity at Re = 100 against the table of Ghia, Ghia and Shin (1982)."""
    reference = json.loads((REFERENCES / "ghia_1982_cavity_re100.json").read_text())
    ref_y, ref_u = np.array(reference["y"]), np.array(reference["u"])
    reynolds, rows, profiles = 100.0, [], {}
    for n in grids:
        c = channel(n, n, lid * n / reynolds)
        c.left.kind = c.right.kind = WALL
        c.top.ux = lid
        s = aero.Solver(c)
        mass = s.mass()
        turnover = int(n / lid)
        previous, change = s.velocity_x(), 1.0
        while change > 1e-8 and s.steps < 200 * turnover:
            s.step(turnover)
            now = s.velocity_x()
            change = float(np.abs(now - previous).max() / lid)
            previous = now
        # The centre line runs between the two middle columns.
        centre = 0.5 * (previous[:, n // 2 - 1] + previous[:, n // 2]) / lid
        y = np.concatenate(([0.0], (np.arange(n) + 0.5) / n, [1.0]))
        u = np.concatenate(([0.0], centre, [1.0]))
        at_reference = np.interp(ref_y[::-1], y, u)[::-1]
        difference = at_reference - ref_u
        profiles[str(n)] = {"y": y.tolist(), "u": u.tolist()}
        rows.append({"cells": n, "steps": s.steps, "relaxation_time": s.relaxation_time,
                     "change_in_last_turnover": change,
                     "max_difference": float(np.abs(difference).max()),
                     "rms_difference": float(np.sqrt((difference**2).mean())),
                     "minimum_u": float(u.min()),
                     "relative_mass_change": s.mass() / mass - 1})
    return {"reference": reference["source"], "lid_velocity_lb": lid, "runs": rows,
            "reference_minimum_u": float(ref_u.min()),
            "series": {"profiles": profiles,
                       "reference": {"y": reference["y"], "u": reference["u"]}},
            "passed": all(r["max_difference"] < 0.01 for r in rows[-2:]),
            "criterion": "on the two finest grids the profile is within 0.01 U of all 17 "
                         "reference points"}


# --- cylinder in a channel ------------------------------------------------------------


def cylinder_setup(cells_per_diameter: int, reynolds: float, peak_lb: float,
                   curved: bool = False):
    """Schaefer-Turek channel: 22 D long, 4.1 D high, cylinder at (2 D, 2 D).

    With `curved` the links into the cylinder are cut at the circle and use interpolated
    bounce-back; without, the cylinder is the staircase of its cells."""
    d = cells_per_diameter
    nx, ny = 22 * d, round(4.1 * d)
    mean = 2 * peak_lb / 3
    c = channel(nx, ny, mean * d / reynolds)
    c.left.kind, c.right.kind = VELOCITY, PRESSURE
    y = np.arange(ny) + 0.5
    c.left.profile_ux = (4 * peak_lb * y * (ny - y) / ny**2).tolist()
    c.left.profile_uy = [0.0] * ny
    s = aero.Solver(c)
    mask = aero.fill_circle(np.zeros((ny, nx), np.uint8), 2 * d, 2 * d, d / 2)
    s.set_obstacles(mask)
    if curved:
        s.set_cuts(aero.cut_circle(mask, 2 * d, 2 * d, d / 2))
    return s, mask, mean


def pressure_difference(s: aero.Solver, mask: np.ndarray, d: int, mean: float) -> float:
    """Front minus back of the cylinder, at the first fluid cells on its axis."""
    row = 2 * d  # the axis y = 2 D lies between rows 2 D - 1 and 2 D
    rho = 0.5 * (s.density()[row - 1] + s.density()[row])
    solid = np.flatnonzero(mask[row] | mask[row - 1])
    front, back = solid.min() - 1, solid.max() + 1
    # Benchmark units: density 1, U_mean = 0.2 at Re 20 and 1.0 at Re 100.
    return float((rho[front] - rho[back]) / 3 / mean**2)


def cylinder_steady(grids: tuple[int, ...] = (10, 20, 40), peak: float = 0.05,
                    curved: bool = False) -> dict:
    """Benchmark 2D-1: steady flow at Re = 20."""
    reference = json.loads((REFERENCES / "schaefer_turek_1996_cylinder.json").read_text())["2D-1"]
    rows = []
    for d in grids:
        s, mask, mean = cylinder_setup(d, 20.0, peak, curved)
        scale = 2 / (mean**2 * d)
        through = int(22 * d / mean)
        previous, change = 0.0, 1.0
        while change > 1e-6 and s.steps < 12 * through:
            s.step(through // 4)
            drag = s.force[0] * scale
            change, previous = abs(drag - previous) / abs(drag), drag
        lift = s.force[1] * scale
        dp = pressure_difference(s, mask, d, mean) * 0.2**2
        rows.append({"cells_per_diameter": d, "grid": [s.nx, s.ny], "steps": s.steps,
                     "relaxation_time": s.relaxation_time, "diverged": s.diverged,
                     "drag": drag, "lift": lift, "pressure_difference": dp,
                     "drag_error_percent": 100 * (drag / reference["drag"] - 1),
                     "pressure_error_percent": 100 * (dp / reference["pressure_difference"] - 1),
                     "lift_difference": lift - reference["lift"]})
    surface = ("The links into the cylinder are cut at the circle and use interpolated "
               "bounce-back." if curved else
               "The cylinder is a staircase of cells, so its effective diameter is known "
               "to about one cell.")
    return {"reference": reference, "peak_velocity_lb": peak, "runs": rows, "curved": curved,
            "passed": abs(rows[-1]["drag_error_percent"]) < 2.0,
            "criterion": "drag within 2 % of the reference at 40 cells per diameter",
            "note": surface + " Lift is two orders smaller than drag here and is reported, "
                    "not judged."}


def cylinder_shedding(curved: bool = False) -> dict:
    """Benchmark 2D-2: periodic vortex shedding at Re = 100."""
    reference = json.loads((REFERENCES / "schaefer_turek_1996_cylinder.json").read_text())["2D-2"]
    rows, series, peak, sample = [], {}, 0.05, 4
    for d in (20, 40):
        s, mask, mean = cylinder_setup(d, 100.0, peak, curved)
        s.initialize(1.0, mean, 0.0)
        scale = 2 / (mean**2 * d)
        unit = d / mean                      # steps per D / U_mean, which is 0.1 s
        total = int(160 * unit)              # 16 s of the benchmark's time
        drag, lift = [], []
        for _ in range(total // sample):
            if s.step(sample) < sample:
                break
            drag.append(s.force[0] * scale)
            lift.append(s.force[1] * scale)
        drag, lift = np.array(drag), np.array(lift)
        t = (np.arange(len(lift)) + 1) * sample / unit * 0.1
        last = t > t[-1] - 4.0               # the last 4 s, about 13 periods
        tl, ll, dl = t[last], lift[last], drag[last]
        # Upward crossings of the mean lift, by linear interpolation.
        centred = ll - ll.mean()
        up = np.flatnonzero((centred[:-1] < 0) & (centred[1:] >= 0))
        crossing = tl[up] - centred[up] * (tl[up + 1] - tl[up]) / (centred[up + 1] - centred[up])
        periods = np.diff(crossing)
        period = float(periods.mean()) if len(periods) else float("nan")
        row = {"cells_per_diameter": d, "grid": [s.nx, s.ny], "steps": s.steps,
               "relaxation_time": s.relaxation_time, "diverged": s.diverged,
               "periods_measured": len(periods),
               "period_spread_percent": float(100 * periods.std() / period)
               if len(periods) else None,
               "drag_max": float(dl.max()), "drag_min": float(dl.min()),
               "drag_mean": float(dl.mean()), "lift_max": float(ll.max()),
               "lift_min": float(ll.min()), "period": period,
               "strouhal": 0.1 / period / 1.0}
        for key in ("drag_max", "drag_mean", "lift_max", "lift_min", "strouhal"):
            row[key + "_error_percent"] = 100 * (row[key] / reference[key] - 1)
        rows.append(row)
        keep = slice(None, None, max(1, len(t) // 4000))
        series[str(d)] = {"t": t[keep].tolist(), "drag": drag[keep].tolist(),
                          "lift": lift[keep].tolist()}
        if d == 40 and not curved:
            np.savez_compressed(RESULTS / "cylinder-shedding-field.npz",
                                vorticity=s.vorticity().astype(np.float32),
                                speed=np.hypot(s.velocity_x(), s.velocity_y()).astype(np.float32),
                                mask=mask, mean_velocity=mean, cells_per_diameter=d)
    fine = rows[-1]
    return {"reference": reference, "peak_velocity_lb": peak, "runs": rows, "series": series,
            "curved": curved,
            "passed": abs(fine["strouhal_error_percent"]) < 2.0
            and abs(fine["drag_mean_error_percent"]) < 3.0,
            "criterion": "at 40 cells per diameter: Strouhal number within 2 % and mean drag "
                         "within 3 % of the reference",
            "note": "Lift amplitude is the most sensitive of the benchmark's quantities and is "
                    "reported with its error, not judged."}


def mach_sensitivity() -> dict:
    """Cavity and steady cylinder again at half the lattice velocity."""
    rows = []
    for lid in (0.1, 0.05):
        r = cavity((128,), lid)["runs"][0]
        rows.append({"case": "cavity, 128 cells", "velocity_lb": lid, "mach": lid * math.sqrt(3),
                     "steps": r["steps"], "max_difference": r["max_difference"],
                     "minimum_u": r["minimum_u"]})
    for peak in (0.05, 0.025):
        r = cylinder_steady((20,), peak)["runs"][0]
        rows.append({"case": "cylinder Re 20, 20 cells per diameter", "velocity_lb": peak,
                     "mach": peak * math.sqrt(3), "steps": r["steps"], "drag": r["drag"],
                     "drag_error_percent": r["drag_error_percent"],
                     "pressure_error_percent": r["pressure_error_percent"]})
    return {"runs": rows, "passed": True,
            "criterion": "none: this case measures how much of the remaining difference "
                         "depends on the Mach number"}


def cylinder_steady_curved() -> dict:
    """Benchmark 2D-1 with the cylinder surface cut at the true circle."""
    return cylinder_steady(curved=True)


def cylinder_shedding_curved() -> dict:
    """Benchmark 2D-2 with the cylinder surface cut at the true circle."""
    return cylinder_shedding(curved=True)


CASES = {
    "couette": couette,
    "poiseuille": poiseuille,
    "taylor-green": taylor_green,
    "cavity": cavity,
    "cylinder-steady": cylinder_steady,
    "cylinder-shedding": cylinder_shedding,
    "mach-sensitivity": mach_sensitivity,
    "cylinder-steady-curved": cylinder_steady_curved,
    "cylinder-shedding-curved": cylinder_shedding_curved,
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("cases", nargs="+", help="case names, 'all' or 'list'")
    names = parser.parse_args().cases
    if names == ["list"]:
        for name, case in CASES.items():
            print(f"{name:26s}{case.__doc__.splitlines()[0]}")
        return 0
    if names == ["all"]:
        names = list(CASES)
    unknown = [n for n in names if n not in CASES]
    if unknown:
        print(f"unknown case: {', '.join(unknown)}", file=sys.stderr)
        return 2
    failed = False
    for name in names:
        started = time.perf_counter()
        result = CASES[name]()
        save(name, result, started)
        failed |= not result["passed"]
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
