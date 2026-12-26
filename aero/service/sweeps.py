"""A sweep: the same tunnel run several times with one parameter changed.

Cases run one after the other in a background thread, each from rest through its ramp
and then for a fixed time at full inlet speed. What is kept per case is the summary a
single run reports, so a sweep cannot show a number a run would not.
"""

from __future__ import annotations

import threading
import time
from typing import Literal

from pydantic import BaseModel, Field, model_validator

from aero.service.runs import Run
from aero.service.scenarios import Spec
from aero.service.store import Store

Parameter = Literal["reynolds", "angle", "cells", "velocity_lb"]

LABELS = {
    "reynolds": "Reynolds number",
    "angle": "angle of attack in degrees",
    "cells": "cells per length",
    "velocity_lb": "lattice velocity",
}


class SweepRequest(BaseModel):
    name: str = Field(min_length=1, max_length=80)
    spec: Spec = Spec()
    parameter: Parameter = "reynolds"
    values: list[float] = Field(min_length=2, max_length=12)
    duration: float = Field(
        60.0, ge=5.0, le=500.0,
        description="time at full inlet speed per case, in reference lengths per velocity",
    )

    @model_validator(mode="after")
    def distinct(self) -> SweepRequest:
        if len(set(self.values)) != len(self.values):
            raise ValueError("the values of a sweep must differ")
        if self.parameter == "angle" and self.spec.body.kind not in ("aerofoil", "polygon"):
            raise ValueError("only an aerofoil or a polygon has an angle of attack")
        for value in self.values:        # every case must be a valid tunnel description
            vary(self.spec, self.parameter, value)
        return self


def vary(spec: Spec, parameter: str, value: float) -> Spec:
    """The spec with one parameter replaced. Validated like any other spec."""
    data = spec.model_dump()
    if parameter == "angle":
        data["body"]["angle"] = value
    elif parameter == "cells":
        if value != int(value):
            raise ValueError("cells per length must be a whole number")
        data["cells"] = int(value)
    else:
        data[parameter] = value
    return Spec.model_validate(data)


class Sweeps:
    """Runs at most one sweep at a time and keeps every sweep in the store."""

    def __init__(self, store: Store) -> None:
        self._store = store
        self._lock = threading.Lock()
        self._thread: threading.Thread | None = None
        self._active: int | None = None
        self._cancel = threading.Event()
        self._closing = False
        self._live: dict | None = None      # progress of the case that is running
        store.interrupt_sweeps()

    def start(self, request: SweepRequest) -> dict:
        with self._lock:
            if self._thread and self._thread.is_alive():
                raise RuntimeError("A sweep is running. Wait for it or cancel it.")
            cases = [{"value": v, "state": "pending"} for v in request.values]
            sweep = self._store.create_sweep(
                request.name.strip(), request.parameter, request.spec.model_dump(),
                request.duration, cases)
            self._active = sweep["id"]
            self._cancel.clear()
            self._thread = threading.Thread(
                target=self._work, args=(sweep["id"], request), name="sweep", daemon=True)
            self._thread.start()
        return self.get(sweep["id"])  # type: ignore[return-value]

    def get(self, sweep_id: int) -> dict | None:
        sweep = self._store.get_sweep(sweep_id)
        if sweep is None:
            return None
        sweep["label"] = LABELS[sweep["parameter"]]
        live = self._live
        if live and live["sweep"] == sweep_id:
            sweep["cases"][live["case"]].update(state="running", progress=live["progress"])
        return sweep

    def list(self) -> list[dict]:
        out = []
        for row in self._store.list_sweeps():
            states = [c["state"] for c in row.pop("cases")]
            row["done"] = sum(s not in ("pending", "running") for s in states)
            row["total"] = len(states)
            row["label"] = LABELS[row["parameter"]]
            out.append(row)
        return out

    def cancel(self, sweep_id: int) -> bool:
        if self._active != sweep_id or not (self._thread and self._thread.is_alive()):
            return False
        self._cancel.set()
        return True

    def delete(self, sweep_id: int) -> bool:
        if self.cancel(sweep_id) and self._thread:
            self._thread.join(timeout=30)
        return self._store.delete_sweep(sweep_id)

    def close(self) -> None:
        self._closing = True
        self._cancel.set()
        if self._thread:
            self._thread.join(timeout=30)

    # --- worker -----------------------------------------------------------------------

    def _work(self, sweep_id: int, request: SweepRequest) -> None:
        cases = [{"value": v, "state": "pending"} for v in request.values]
        state = "done"
        for index, value in enumerate(request.values):
            if self._cancel.is_set():
                state = "cancelled"
                break
            cases[index] = self._case(sweep_id, index, request, value)
            if cases[index]["state"] == "cancelled":
                cases[index] = {"value": value, "state": "pending"}
                state = "cancelled"
                break
            self._store.update_sweep(sweep_id, "running", cases)
        self._live = None
        if state == "cancelled" and self._closing:
            state = "interrupted"       # the service stopped; nobody asked for this
        self._store.update_sweep(sweep_id, state, cases)

    def _case(self, sweep_id: int, index: int, request: SweepRequest, value: float) -> dict:
        started = time.perf_counter()
        try:
            run = Run(vary(request.spec, request.parameter, value))
        except ValueError as error:
            # The description was valid but the tunnel could not be built.
            return {"value": value, "state": "refused", "reason": str(error)}
        try:
            solver, spec = run.scenario.solver, run.spec
            per_time = run.scenario.reference_cells / spec.velocity_lb
            total = run.scenario.ramp_steps + round(request.duration * per_time)
            run.step(total)
            while solver.steps < total and run.state != "diverged":
                if self._cancel.is_set():
                    return {"value": value, "state": "cancelled"}
                self._live = {"sweep": sweep_id, "case": index,
                              "progress": solver.steps / total}
                time.sleep(0.1)
            time.sleep(0.05)        # let the worker record its last sample
            info = run.info()
            return {
                "value": value,
                "state": "diverged" if info["state"] == "diverged" else "done",
                "steps": info["steps"],
                "time": info["time"],
                "grid": info["grid"],
                "relaxation_time": info["relaxation_time"],
                "mach": info["mach"],
                "warnings": [w["code"] for w in info["warnings"]],
                "wall_time_s": round(time.perf_counter() - started, 1),
                **info["summary"],
            }
        finally:
            run.close()


def sweep_csv(sweep: dict) -> str:
    keys = ["state", "steps", "grid", "relaxation_time", "mach", "drag_mean", "lift_mean",
            "lift_amplitude", "strouhal", "periods", "warnings"]
    lines = [",".join([sweep["parameter"], *keys])]
    for case in sweep["cases"]:
        cells = [f"{case['value']:g}"]
        for key in keys:
            value = case.get(key)
            if value is None:
                cells.append("")
            elif isinstance(value, list):
                cells.append(" ".join(str(v) for v in value))
            elif isinstance(value, float):
                cells.append(f"{value:.9g}")
            else:
                cells.append(str(value))
        lines.append(",".join(cells))
    return "\n".join(lines) + "\n"
