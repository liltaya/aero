"""Saved experiments in one SQLite file. The standard library is enough for this."""

from __future__ import annotations

import json
import sqlite3
import threading
from datetime import UTC, datetime
from pathlib import Path

from aero.service.runs import Run

SCHEMA = """
create table if not exists experiment (
    id integer primary key autoincrement,
    name text not null,
    saved_at text not null,
    spec text not null,
    info text not null,
    history text not null
)
"""

SWEEPS = """
create table if not exists sweep (
    id integer primary key autoincrement,
    name text not null,
    created_at text not null,
    parameter text not null,
    spec text not null,
    duration real not null,
    state text not null,
    cases text not null
)
"""


def now() -> str:
    return datetime.now(UTC).isoformat(timespec="seconds")


class Store:
    def __init__(self, path: str | Path) -> None:
        self._lock = threading.Lock()
        if str(path) != ":memory:":
            Path(path).parent.mkdir(parents=True, exist_ok=True)
        self._db = sqlite3.connect(str(path), check_same_thread=False)
        self._db.row_factory = sqlite3.Row
        with self._lock, self._db:
            self._db.execute(SCHEMA)
            self._db.execute(SWEEPS)

    def save(self, run: Run, name: str) -> dict:
        info = run.info()
        row = (name, now(), json.dumps(info["spec"]), json.dumps(info),
               json.dumps(run.history(limit=2000)))
        with self._lock, self._db:
            cursor = self._db.execute(
                "insert into experiment (name, saved_at, spec, info, history) "
                "values (?, ?, ?, ?, ?)", row)
        return self.get(cursor.lastrowid)  # type: ignore[arg-type,return-value]

    def list(self) -> list[dict]:
        with self._lock:
            rows = self._db.execute(
                "select id, name, saved_at, info from experiment order by id desc").fetchall()
        out = []
        for r in rows:
            info = json.loads(r["info"])
            out.append({"id": r["id"], "name": r["name"], "saved_at": r["saved_at"],
                        "body": info["spec"]["body"]["kind"],
                        "reynolds": info["spec"]["reynolds"], "cells": info["spec"]["cells"],
                        "steps": info["steps"], "time": info["time"],
                        "summary": info["summary"]})
        return out

    def get(self, experiment_id: int) -> dict | None:
        with self._lock:
            r = self._db.execute(
                "select * from experiment where id = ?", (experiment_id,)).fetchone()
        if r is None:
            return None
        return {"id": r["id"], "name": r["name"], "saved_at": r["saved_at"],
                "info": json.loads(r["info"]), "history": json.loads(r["history"])}

    def delete(self, experiment_id: int) -> bool:
        with self._lock, self._db:
            return self._db.execute(
                "delete from experiment where id = ?", (experiment_id,)).rowcount > 0

    # --- sweeps -----------------------------------------------------------------------

    def create_sweep(self, name: str, parameter: str, spec: dict, duration: float,
                     cases: list[dict]) -> dict:
        row = (name, now(), parameter, json.dumps(spec), duration, "running",
               json.dumps(cases))
        with self._lock, self._db:
            cursor = self._db.execute(
                "insert into sweep (name, created_at, parameter, spec, duration, state, cases) "
                "values (?, ?, ?, ?, ?, ?, ?)", row)
        return self.get_sweep(cursor.lastrowid)  # type: ignore[arg-type,return-value]

    def update_sweep(self, sweep_id: int, state: str, cases: list[dict]) -> None:
        with self._lock, self._db:
            self._db.execute("update sweep set state = ?, cases = ? where id = ?",
                             (state, json.dumps(cases), sweep_id))

    def interrupt_sweeps(self) -> None:
        """A sweep that was running when the service stopped did not finish."""
        with self._lock, self._db:
            self._db.execute("update sweep set state = 'interrupted' where state = 'running'")

    def get_sweep(self, sweep_id: int) -> dict | None:
        with self._lock:
            r = self._db.execute("select * from sweep where id = ?", (sweep_id,)).fetchone()
        if r is None:
            return None
        return {"id": r["id"], "name": r["name"], "created_at": r["created_at"],
                "parameter": r["parameter"], "spec": json.loads(r["spec"]),
                "duration": r["duration"], "state": r["state"], "cases": json.loads(r["cases"])}

    def list_sweeps(self) -> list[dict]:
        with self._lock:
            rows = self._db.execute(
                "select id, name, created_at, parameter, state, cases from sweep "
                "order by id desc").fetchall()
        return [{"id": r["id"], "name": r["name"], "created_at": r["created_at"],
                 "parameter": r["parameter"], "state": r["state"],
                 "cases": json.loads(r["cases"])} for r in rows]

    def delete_sweep(self, sweep_id: int) -> bool:
        with self._lock, self._db:
            return self._db.execute("delete from sweep where id = ?", (sweep_id,)).rowcount > 0

    def close(self) -> None:
        self._db.close()
