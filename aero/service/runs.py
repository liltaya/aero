"""A run: one solver advanced by its own thread, with a force history and a latest frame."""

from __future__ import annotations

import math
import struct
import threading
import time
import uuid

import numpy as np

from aero.service.scenarios import FLUIDS, Scenario, Spec, build

SAMPLE = 10             # steps between two force samples
FRAME_INTERVAL = 1 / 15  # seconds between two field snapshots
HISTORY_LIMIT = 200_000  # samples kept; older ones are thinned out
FIELDS = ("ux", "uy", "density", "vorticity")


class Run:
    def __init__(self, spec: Spec) -> None:
        self.id = uuid.uuid4().hex[:12]
        self.spec = spec
        self.scenario: Scenario = build(spec)
        self.state = "paused"       # paused, running, diverged
        self._lock = threading.Lock()
        self._wake = threading.Event()
        self._stop = False
        self._budget = 0            # steps to do while paused (single stepping)
        self._steps: list[int] = []
        self._drag: list[float] = []
        self._lift: list[float] = []
        self._stride = 1
        self._frame: bytes = b""
        self._frame_number = 0
        self._rate = 0.0
        self._mass0 = self.scenario.solver.mass()
        self._snapshot()
        self._thread = threading.Thread(target=self._work, name=f"run-{self.id}", daemon=True)
        self._thread.start()

    # --- control ----------------------------------------------------------------------

    def start(self) -> None:
        with self._lock:
            if self.state == "paused":
                self.state = "running"
        self._wake.set()

    def pause(self) -> None:
        with self._lock:
            if self.state == "running":
                self.state = "paused"

    def step(self, steps: int) -> None:
        with self._lock:
            if self.state == "paused":
                self._budget += max(1, steps)
        self._wake.set()

    def close(self) -> None:
        self._stop = True
        self._wake.set()
        self._thread.join(timeout=10)

    # --- worker -----------------------------------------------------------------------

    def _work(self) -> None:
        solver = self.scenario.solver
        last_frame = 0.0
        while not self._stop:
            with self._lock:
                running = self.state == "running"
                todo = SAMPLE if running else min(self._budget, SAMPLE)
            if todo == 0:
                self._wake.clear()
                self._wake.wait(timeout=0.5)
                continue
            ramp = self.scenario.ramp_steps
            if solver.edge_scale < 1.0:
                # Half a cosine from rest to full speed, taken at the middle of the chunk.
                at = min(1.0, (solver.steps + 0.5 * todo) / ramp)
                solver.edge_scale = 1.0 if solver.steps + todo >= ramp else (
                    0.5 * (1.0 - math.cos(math.pi * at)))
            started = time.perf_counter()
            done = solver.step(todo)        # releases the interpreter lock
            elapsed = time.perf_counter() - started
            fx, fy = solver.force
            with self._lock:
                if not running:
                    self._budget -= todo
                if done:
                    self._record(solver.steps, fx, fy)
                    rate = done * solver.fluid_cells / max(elapsed, 1e-9)
                    self._rate = rate if self._rate == 0 else 0.9 * self._rate + 0.1 * rate
                if solver.diverged:
                    self.state = "diverged"
                    self._budget = 0
                idle = self.state != "running" and self._budget == 0
            now = time.perf_counter()
            if idle or now - last_frame >= FRAME_INTERVAL:
                self._snapshot()
                last_frame = now

    def _record(self, steps: int, fx: float, fy: float) -> None:
        k = self.scenario.coefficient
        if len(self._steps) and (steps - self._steps[-1]) < SAMPLE * self._stride:
            return
        self._steps.append(steps)
        self._drag.append(fx * k)
        self._lift.append(fy * k)
        if len(self._steps) > HISTORY_LIMIT:
            self._steps, self._drag, self._lift = (
                self._steps[::2], self._drag[::2], self._lift[::2])
            self._stride *= 2

    def _snapshot(self) -> None:
        solver = self.scenario.solver
        arrays = [solver.velocity_x(), solver.velocity_y(), solver.density(), solver.vorticity()]
        header = struct.pack("<4sIIIq", b"AERO", 1, solver.nx, solver.ny, solver.steps)
        payload = b"".join(a.astype("<f4").tobytes() for a in arrays)
        with self._lock:
            self._frame = header + payload
            self._frame_number += 1

    # --- reading ----------------------------------------------------------------------

    def frame(self, after: int = -1) -> tuple[int, bytes] | None:
        """The latest frame if it is newer than `after`.

        Layout, little endian: "AERO", version, nx, ny (uint32), steps (int64), then ux,
        uy, density and vorticity as float32 arrays of ny * nx values, row 0 at the bottom.
        """
        with self._lock:
            if self._frame_number == after:
                return None
            return self._frame_number, self._frame

    def history(self, limit: int | None = None) -> dict:
        with self._lock:
            steps, drag, lift = list(self._steps), list(self._drag), list(self._lift)
        if limit and len(steps) > limit:
            stride = math.ceil(len(steps) / limit)
            steps, drag, lift = steps[::stride], drag[::stride], lift[::stride]
        per_time = self.spec.velocity_lb / self.scenario.reference_cells
        return {"steps": steps, "time": [s * per_time for s in steps], "drag": drag, "lift": lift}

    def summary(self) -> dict:
        """Averages over the later half of the time at full inlet speed, and the shedding
        frequency if the lift is periodic."""
        h = self.history()
        t, drag, lift = np.array(h["time"]), np.array(h["drag"]), np.array(h["lift"])
        out: dict = {"samples": 0, "window": None, "drag_mean": None, "lift_mean": None,
                     "lift_amplitude": None, "strouhal": None, "periods": 0}
        if len(t) == 0:
            return out
        full_speed = (self.scenario.ramp_steps * self.spec.velocity_lb
                      / self.scenario.reference_cells)
        late = t >= full_speed + 0.5 * (t[-1] - full_speed)
        t, drag, lift = t[late], drag[late], lift[late]
        out["samples"] = int(len(t))
        if len(t) < 20 or t[0] < full_speed:
            return out
        out.update(window=[float(t[0]), float(t[-1])], drag_mean=float(drag.mean()),
                   lift_mean=float(lift.mean()),
                   lift_amplitude=float(0.5 * (lift.max() - lift.min())))
        centred = lift - lift.mean()
        if out["lift_amplitude"] < 1e-4:
            return out
        up = np.flatnonzero((centred[:-1] < 0) & (centred[1:] >= 0))
        if len(up) < 4:
            return out
        crossing = t[up] - centred[up] * (t[up + 1] - t[up]) / (centred[up + 1] - centred[up])
        periods = np.diff(crossing)
        # A number is only given for a regular signal: periods within 5 % of each other.
        if periods.std() < 0.05 * periods.mean():
            out.update(strouhal=float(1.0 / periods.mean()), periods=int(len(periods)))
        return out

    def info(self) -> dict:
        scenario, spec, solver = self.scenario, self.spec, self.scenario.solver
        s = scenario.scales
        fluid = FLUIDS[spec.fluid]
        velocity = spec.reynolds * fluid["viscosity"] / spec.length_m
        with self._lock:
            state, rate = self.state, self._rate
            last = (self._drag[-1], self._lift[-1]) if self._drag else (None, None)
        return {
            "id": self.id,
            "state": state,
            "spec": spec.model_dump(),
            "grid": [solver.nx, solver.ny],
            "fluid_cells": solver.fluid_cells,
            "cut_links": solver.cut_links,
            "steps": solver.steps,
            "time": solver.steps * spec.velocity_lb / scenario.reference_cells,
            "inlet": solver.edge_scale,
            "ramp_time": scenario.ramp_steps * spec.velocity_lb / scenario.reference_cells,
            "reference": scenario.reference_name,
            "relaxation_time": solver.relaxation_time,
            "mach": s.mach,
            "cell_reynolds": s.cell_reynolds,
            "blockage": scenario.blockage,
            "warnings": scenario.warnings,
            "drag": last[0],
            "lift": last[1],
            "max_speed": solver.max_speed() / spec.velocity_lb,
            "mass_change": solver.mass() / self._mass0 - 1.0,
            "updates_per_second": rate,
            "physical": {
                "fluid": fluid["label"],
                "velocity": velocity,
                "cell": s.cell,
                "step": s.step,
                # Newtons per metre of span for a force coefficient of one.
                "force_per_coefficient": 0.5 * fluid["density"] * velocity**2 * spec.length_m,
            },
            "summary": self.summary(),
        }


class Runs:
    """The runs of this process. A small fixed number, because each one uses all cores."""

    LIMIT = 3

    def __init__(self) -> None:
        self._runs: dict[str, Run] = {}
        self._lock = threading.Lock()

    def create(self, spec: Spec) -> Run:
        with self._lock:
            if len(self._runs) >= self.LIMIT:
                raise RuntimeError(
                    f"{self.LIMIT} runs exist already. Delete one before starting another."
                )
            run = Run(spec)
            self._runs[run.id] = run
            return run

    def get(self, run_id: str) -> Run | None:
        return self._runs.get(run_id)

    def all(self) -> list[Run]:
        return list(self._runs.values())

    def delete(self, run_id: str) -> bool:
        with self._lock:
            run = self._runs.pop(run_id, None)
        if run:
            run.close()
        return run is not None

    def close(self) -> None:
        for run_id in list(self._runs):
            self.delete(run_id)
