"""Builds docs/validation.md and its figures from the files in validation/results.

    python validation/report.py

The page is generated, so a number in it cannot differ from the run that produced it.
"""

from __future__ import annotations

import json
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).parent.parent
RESULTS = ROOT / "validation" / "results"
FIGURES = ROOT / "docs" / "figures"
INK, MUTED, BLUE, RED = "#1b1f24", "#6b7280", "#1f6feb", "#c2410c"

plt.rcParams.update({
    "font.size": 10, "axes.spines.top": False, "axes.spines.right": False,
    "axes.edgecolor": MUTED, "axes.labelcolor": INK, "xtick.color": MUTED,
    "ytick.color": MUTED, "axes.grid": True, "grid.color": "#e5e7eb", "grid.linewidth": 0.6,
    "figure.dpi": 160, "savefig.bbox": "tight",
})


def load(name: str) -> dict | None:
    path = RESULTS / f"{name}.json"
    return json.loads(path.read_text()) if path.exists() else None


def verdict(result: dict) -> str:
    return "passed" if result["passed"] else "**failed**"


def table(header: list[str], rows: list[list[str]]) -> str:
    lines = ["| " + " | ".join(header) + " |", "|" + "---|" * len(header)]
    lines += ["| " + " | ".join(row) + " |" for row in rows]
    return "\n".join(lines)


def provenance(result: dict) -> str:
    env = result["environment"]
    return (f"Command: `{result['command']}` ({result['wall_time_s']} s on {env['cpu']}, "
            f"{env['logical_cores']} cores, {env['compiler']}).")


def figure_taylor_green(result: dict) -> None:
    n = np.array([r["cells"] for r in result["runs"]])
    error = np.array([r["relative_l2_error"] for r in result["runs"]])
    fig, ax = plt.subplots(figsize=(4.6, 3.4))
    ax.loglog(n, error[0] * (n[0] / n) ** 2, color=MUTED, lw=1, ls="--")
    ax.loglog(n, error, color=BLUE, lw=2, marker="o", ms=7)
    ax.annotate("second order", (n[-1], error[0] * (n[0] / n[-1]) ** 2), color=MUTED,
                xytext=(-4, -14), textcoords="offset points", ha="right")
    ax.annotate("measured", (n[1], error[1]), color=INK, xytext=(8, 6),
                textcoords="offset points")
    ax.set_xticks(n, [str(v) for v in n])
    ax.minorticks_off()
    ax.set_xlabel("cells per box length")
    ax.set_ylabel("relative L2 error of the velocity")
    ax.set_title("Taylor-Green vortex: error against resolution", loc="left", color=INK)
    fig.savefig(FIGURES / "taylor-green-convergence.png")
    plt.close(fig)


def figure_cavity(result: dict) -> None:
    series = result["series"]
    finest = str(result["runs"][-1]["cells"])
    fig, ax = plt.subplots(figsize=(4.6, 4.2))
    ax.plot(series["profiles"][finest]["u"], series["profiles"][finest]["y"], color=BLUE, lw=2,
            label=f"AERO, {finest} x {finest} cells")
    ax.plot(series["reference"]["u"], series["reference"]["y"], ls="none", marker="o", ms=6,
            mfc="white", mec=INK, mew=1.3, label="Ghia, Ghia and Shin (1982)")
    ax.set_xlabel("u / U on the vertical centre line")
    ax.set_ylabel("y / L")
    ax.set_title("Lid-driven cavity at Re = 100", loc="left", color=INK)
    ax.legend(frameon=False, loc="lower right")
    fig.savefig(FIGURES / "cavity-centre-line.png")
    plt.close(fig)


def figure_shedding(result: dict) -> None:
    finest = str(result["runs"][-1]["cells_per_diameter"])
    s, ref = result["series"][finest], result["reference"]
    t, drag, lift = np.array(s["t"]), np.array(s["drag"]), np.array(s["lift"])
    show = t > t[-1] - 3.0
    fig, axes = plt.subplots(2, 1, figsize=(6.4, 4.6), sharex=True)
    for ax, values, name, band in (
        (axes[0], drag, "drag coefficient", (ref["drag_min"], ref["drag_max"])),
        (axes[1], lift, "lift coefficient", (ref["lift_min"], ref["lift_max"])),
    ):
        ax.axhspan(*band, color="#e5e7eb", lw=0)
        ax.plot(t[show], values[show], color=BLUE, lw=1.6)
        ax.set_ylabel(name)
    axes[0].set_title(f"Cylinder at Re = 100, {finest} cells per diameter. "
                      "Grey: range of the reference", loc="left", color=INK, fontsize=10)
    axes[1].set_xlabel("time in s of the benchmark")
    fig.savefig(FIGURES / "cylinder-forces.png")
    plt.close(fig)


def figure_wake() -> bool:
    path = RESULTS / "cylinder-shedding-field.npz"
    if not path.exists():
        return False
    data = np.load(path)
    d, mean = int(data["cells_per_diameter"]), float(data["mean_velocity"])
    vorticity = data["vorticity"] * d / mean      # in units of U_mean / D
    ny, nx = vorticity.shape
    fig, ax = plt.subplots(figsize=(8.4, 2.1))
    image = ax.imshow(np.ma.masked_where(data["mask"] > 0, vorticity), origin="lower",
                      cmap="RdBu_r", vmin=-6, vmax=6, extent=(0, nx / d, 0, ny / d),
                      interpolation="bilinear")
    ax.imshow(np.ma.masked_where(data["mask"] == 0, data["mask"]), origin="lower", cmap="gray",
              vmin=0, vmax=4, extent=(0, nx / d, 0, ny / d), interpolation="nearest")
    ax.grid(False)
    ax.set_xlabel("x / D")
    ax.set_ylabel("y / D")
    ax.set_title("Computed vorticity at the end of the Re = 100 run", loc="left", color=INK,
                 fontsize=10)
    bar = fig.colorbar(image, ax=ax, fraction=0.02, pad=0.01)
    bar.set_label("vorticity D / U")
    fig.savefig(FIGURES / "cylinder-wake-vorticity.png")
    plt.close(fig)
    return True


def main() -> None:
    FIGURES.mkdir(parents=True, exist_ok=True)
    out = ["# Validation", "",
           "Generated by `python validation/report.py` from the files in `validation/results`.",
           "Each of those files is written by `python validation/run.py <case>`. No number on",
           "this page was typed in.", ""]
    summary = []

    if r := load("couette"):
        summary.append(["Couette flow", "exact solution", verdict(r)])
        out += ["## Couette flow", "", r["exact"] + ". " + r["criterion"] + ".", "",
                table(["cells across", "steps", "largest error / U"],
                      [[str(x["cells"]), str(x["steps"]), f"{x['max_error_over_U']:.1e}"]
                       for x in r["runs"]]), "", provenance(r), ""]

    if r := load("poiseuille"):
        summary.append(["Poiseuille flow", "exact solution", verdict(r)])
        out += ["## Poiseuille flow", "", r["exact"] + ". " + r["criterion"] + ".", "",
                table(["magic parameter", "cells across", "largest error / peak"],
                      [[x["magic"], str(x["cells"]), f"{x['max_error_over_peak']:.1e}"]
                       for x in r["runs"]]), "",
                f"With 1/4 the error falls with order {r['order_with_magic_1_4']:.2f}: the wall is "
                "then slightly off the half-way point, by an amount that shrinks with the cell.",
                "", provenance(r), ""]

    if r := load("taylor-green"):
        figure_taylor_green(r)
        summary.append(["Taylor-Green vortex", "exact solution, 4 grids", verdict(r)])
        orders = ["", *[f"{o:.2f}" for o in r["observed_orders"]]]
        out += ["## Taylor-Green vortex", "", r["exact"] + ".", "",
                "Scaling: " + r["scaling"] + ". " + r["criterion"] + ".", "",
                table(["cells", "steps", "relative L2 error", "observed order", "mass change"],
                      [[str(x["cells"]), str(x["steps"]), f"{x['relative_l2_error']:.3e}", o,
                        f"{x['relative_mass_change']:.1e}"]
                       for x, o in zip(r["runs"], orders, strict=True)]), "",
                "![Error against resolution](figures/taylor-green-convergence.png)", "",
                provenance(r), ""]

    if r := load("cavity"):
        figure_cavity(r)
        summary.append(["Lid-driven cavity, Re 100", "Ghia, Ghia and Shin (1982)", verdict(r)])
        out += ["## Lid-driven cavity at Re = 100", "", "Reference: " + r["reference"] + ".", "",
                r["criterion"] + ". Lid velocity in lattice units: "
                f"{r['lid_velocity_lb']}. The reference minimum of u / U is "
                f"{r['reference_minimum_u']:.5f}.", "",
                table(["cells", "steps", "largest difference / U", "rms difference / U",
                       "minimum u / U", "mass change"],
                      [[str(x["cells"]), str(x["steps"]), f"{x['max_difference']:.4f}",
                        f"{x['rms_difference']:.4f}", f"{x['minimum_u']:.5f}",
                        f"{x['relative_mass_change']:.1e}"] for x in r["runs"]]), "",
                "![Centre line profile](figures/cavity-centre-line.png)", "",
                "The largest difference stops falling while the minimum keeps moving with the "
                "grid. The section on the Mach number below tests whether that is "
                "compressibility. The reference table was computed in 1982 on 129 x 129 points; "
                "a comparison with a newer table (Marchi, Suero and Araki 2009, on 1024 x 1024 "
                "volumes) has not been made.", "", provenance(r), ""]

    def steady_table(r: dict) -> str:
        return table(["cells per diameter", "grid", "steps", "drag", "error",
                      "pressure difference", "error", "lift"],
                     [[str(x["cells_per_diameter"]), f"{x['grid'][0]} x {x['grid'][1]}",
                       str(x["steps"]), f"{x['drag']:.4f}", f"{x['drag_error_percent']:+.2f} %",
                       f"{x['pressure_difference']:.4f}", f"{x['pressure_error_percent']:+.2f} %",
                       f"{x['lift']:.4f}"] for x in r["runs"]])

    def shedding_table(r: dict) -> str:
        ref = r["reference"]
        rows = [["reference", "", f"{ref['strouhal']:.4f}", "", f"{ref['drag_mean']:.4f}", "",
                 f"{ref['drag_max']:.4f}", f"{ref['lift_max']:.4f}", "", f"{ref['lift_min']:.4f}"]]
        rows += [[str(x["cells_per_diameter"]), f"{x['grid'][0]} x {x['grid'][1]}",
                  f"{x['strouhal']:.4f}", f"{x['strouhal_error_percent']:+.2f} %",
                  f"{x['drag_mean']:.4f}", f"{x['drag_mean_error_percent']:+.2f} %",
                  f"{x['drag_max']:.4f}", f"{x['lift_max']:.4f}",
                  f"{x['lift_max_error_percent']:+.2f} %", f"{x['lift_min']:.4f}"]
                 for x in r["runs"]]
        return table(["cells per diameter", "grid", "Strouhal", "error", "mean drag", "error",
                      "largest drag", "largest lift", "error", "smallest lift"], rows)

    stairs, curved = load("cylinder-steady"), load("cylinder-steady-curved")
    if stairs:
        ref = stairs["reference"]
        summary.append(["Cylinder in a channel, Re 20, staircase surface",
                        "Schäfer and Turek (1996), 2D-1", verdict(stairs)])
        out += ["## Cylinder in a channel at Re = 20 (benchmark 2D-1)", "",
                f"Reference: drag {ref['drag']:.4f}, lift {ref['lift']:.4f}, pressure difference "
                f"{ref['pressure_difference']:.4f}. " + stairs["criterion"] + ".", "",
                "### Staircase surface", "", steady_table(stairs), "", stairs["note"], "",
                provenance(stairs), ""]
    if curved:
        summary.append(["Cylinder in a channel, Re 20, interpolated surface",
                        "Schäfer and Turek (1996), 2D-1", verdict(curved)])
        out += ["### Interpolated surface", "", steady_table(curved), "", curved["note"], "",
                provenance(curved), ""]

    stairs, curved = load("cylinder-shedding"), load("cylinder-shedding-curved")
    if stairs:
        figure_shedding(stairs)
        summary.append(["Cylinder in a channel, Re 100, staircase surface",
                        "Schäfer and Turek (1996), 2D-2", verdict(stairs)])
        out += ["## Cylinder in a channel at Re = 100 (benchmark 2D-2)", "",
                stairs["criterion"] + ".", "", "### Staircase surface", "",
                shedding_table(stairs), "", stairs["note"], "",
                "![Force coefficients](figures/cylinder-forces.png)", ""]
        if figure_wake():
            out += ["![Vorticity of the wake](figures/cylinder-wake-vorticity.png)", ""]
        out += [provenance(stairs), ""]
    if curved:
        summary.append(["Cylinder in a channel, Re 100, interpolated surface",
                        "Schäfer and Turek (1996), 2D-2", verdict(curved)])
        out += ["### Interpolated surface", "", shedding_table(curved), "",
                "The links into the cylinder are cut at the circle and use interpolated "
                "bounce-back. " + curved["note"], "", provenance(curved), ""]

    if r := load("mach-sensitivity"):
        rows = []
        for x in r["runs"]:
            what = (f"largest difference {x['max_difference']:.4f} U, minimum u / U "
                    f"{x['minimum_u']:.5f}" if "max_difference" in x else
                    f"drag error {x['drag_error_percent']:+.2f} %, pressure difference error "
                    f"{x['pressure_error_percent']:+.2f} %")
            rows.append([x["case"], f"{x['velocity_lb']}", f"{x['mach']:.3f}", str(x["steps"]),
                         what])

        def delta(a: int, b: int, key: str, runs: list = r["runs"]) -> float:
            return runs[a][key] - runs[b][key]

        out += ["## How much depends on the Mach number", "",
                "The method is weakly compressible. The same two cases were run again at half "
                "the lattice velocity, which halves the Mach number and doubles the steps.", "",
                table(["case", "lattice velocity", "Mach number", "steps", "result"], rows), "",
                "Halving the Mach number changes the largest cavity difference by "
                f"{delta(1, 0, 'max_difference'):+.4f} U, the cylinder drag error by "
                f"{delta(3, 2, 'drag_error_percent'):+.2f} percentage points and the error of "
                f"the pressure difference by {delta(3, 2, 'pressure_error_percent'):+.2f} points.",
                "",
                provenance(r), ""]

    head = out[:6] + [table(["Case", "Compared with", "Result"], summary), ""]
    (ROOT / "docs" / "validation.md").write_text("\n".join(head + out[6:]))
    print(f"wrote docs/validation.md with {len(summary)} cases")


if __name__ == "__main__":
    main()
