"""HTTP and WebSocket interface of the tunnel.

    python -m aero.service            # http://127.0.0.1:8000

It listens on the loopback address only and has no accounts: it is a tool for one person
on their own machine.
"""

from __future__ import annotations

import asyncio
import os
from contextlib import asynccontextmanager
from pathlib import Path

from fastapi import FastAPI, HTTPException, Query, WebSocket, WebSocketDisconnect
from fastapi.responses import PlainTextResponse, Response
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

from aero.service import export
from aero.service.runs import FIELDS, Run, Runs
from aero.service.scenarios import FLUIDS, MAX_CELLS, Spec
from aero.service.store import Store
from aero.service.sweeps import SweepRequest, Sweeps, sweep_csv

WEB = Path(__file__).resolve().parents[2] / "web" / "dist"


class SaveRequest(BaseModel):
    name: str = Field(min_length=1, max_length=80)


class StepRequest(BaseModel):
    steps: int = Field(10, ge=1, le=100_000)


def create_app(database: str | Path | None = None) -> FastAPI:
    runs = Runs()
    store = Store(database or os.environ.get("AERO_DATABASE", "data/aero.sqlite"))

    sweeps = Sweeps(store)

    @asynccontextmanager
    async def lifespan(_: FastAPI):
        yield
        sweeps.close()
        runs.close()
        store.close()

    app = FastAPI(title="AERO", version="0.3.0", lifespan=lifespan)

    def find(run_id: str) -> Run:
        run = runs.get(run_id)
        if run is None:
            raise HTTPException(404, "no such run")
        return run

    @app.get("/api/options")
    def options() -> dict:
        return {
            "bodies": [
                {"kind": "cylinder", "label": "Cylinder", "reference": "diameter"},
                {"kind": "square", "label": "Square", "reference": "side"},
                {"kind": "plate", "label": "Flat plate across the stream",
                 "reference": "height"},
                {"kind": "aerofoil", "label": "NACA four-digit aerofoil", "reference": "chord"},
                {"kind": "vehicle", "label": "Car outline above a moving floor",
                 "reference": "height"},
            ],
            "fluids": {k: v["label"] for k, v in FLUIDS.items()},
            "fields": list(FIELDS),
            "max_cells": MAX_CELLS,
            "defaults": Spec().model_dump(),
        }

    @app.post("/api/runs", status_code=201)
    def create_run(spec: Spec) -> dict:
        try:
            return runs.create(spec).info()
        except ValueError as error:      # geometry or solver refused it
            raise HTTPException(422, str(error)) from error
        except RuntimeError as error:
            raise HTTPException(409, str(error)) from error

    @app.get("/api/runs")
    def list_runs() -> list[dict]:
        return [run.info() for run in runs.all()]

    @app.get("/api/runs/{run_id}")
    def get_run(run_id: str) -> dict:
        return find(run_id).info()

    @app.delete("/api/runs/{run_id}", status_code=204)
    def delete_run(run_id: str) -> None:
        if not runs.delete(run_id):
            raise HTTPException(404, "no such run")

    @app.post("/api/runs/{run_id}/start")
    def start(run_id: str) -> dict:
        run = find(run_id)
        run.start()
        return run.info()

    @app.post("/api/runs/{run_id}/pause")
    def pause(run_id: str) -> dict:
        run = find(run_id)
        run.pause()
        return run.info()

    @app.post("/api/runs/{run_id}/step")
    def step(run_id: str, request: StepRequest) -> dict:
        run = find(run_id)
        run.step(request.steps)
        return run.info()

    @app.get("/api/runs/{run_id}/history")
    def history(run_id: str, limit: int = Query(2000, ge=10, le=20_000)) -> dict:
        return find(run_id).history(limit)

    @app.get("/api/runs/{run_id}/mask")
    def mask(run_id: str) -> Response:
        """One byte per cell, row 0 at the bottom: 0 fluid, 1 body."""
        return Response(find(run_id).scenario.mask.tobytes(), media_type="application/octet-stream")

    @app.get("/api/runs/{run_id}/frame")
    def frame(run_id: str) -> Response:
        latest = find(run_id).frame()
        assert latest is not None
        return Response(latest[1], media_type="application/octet-stream")

    @app.get("/api/runs/{run_id}/export")
    def export_run(run_id: str, format: str = Query("csv", pattern="^(csv|json|vtk)$")):
        run = find(run_id)
        name = f"aero-{run.id}-step-{run.scenario.solver.steps}"
        if run.state == "running":
            raise HTTPException(409, "pause the run before exporting, so the file is one step")
        if format == "csv":
            return PlainTextResponse(export.history_csv(run), media_type="text/csv", headers={
                "Content-Disposition": f'attachment; filename="{name}.csv"'})
        if format == "json":
            return PlainTextResponse(export.run_json(run), media_type="application/json",
                                     headers={"Content-Disposition":
                                              f'attachment; filename="{name}.json"'})
        return Response(export.fields_vtk(run), media_type="application/octet-stream", headers={
            "Content-Disposition": f'attachment; filename="{name}.vtk"'})

    @app.post("/api/runs/{run_id}/save", status_code=201)
    def save(run_id: str, request: SaveRequest) -> dict:
        return store.save(find(run_id), request.name.strip())

    @app.get("/api/experiments")
    def experiments() -> list[dict]:
        return store.list()

    @app.get("/api/experiments/{experiment_id}")
    def experiment(experiment_id: int) -> dict:
        found = store.get(experiment_id)
        if found is None:
            raise HTTPException(404, "no such experiment")
        return found

    @app.delete("/api/experiments/{experiment_id}", status_code=204)
    def delete_experiment(experiment_id: int) -> None:
        if not store.delete(experiment_id):
            raise HTTPException(404, "no such experiment")

    @app.post("/api/sweeps", status_code=201)
    def start_sweep(request: SweepRequest) -> dict:
        try:
            return sweeps.start(request)
        except RuntimeError as error:
            raise HTTPException(409, str(error)) from error

    @app.get("/api/sweeps")
    def list_sweeps() -> list[dict]:
        return sweeps.list()

    def find_sweep(sweep_id: int) -> dict:
        found = sweeps.get(sweep_id)
        if found is None:
            raise HTTPException(404, "no such sweep")
        return found

    @app.get("/api/sweeps/{sweep_id}")
    def get_sweep(sweep_id: int) -> dict:
        return find_sweep(sweep_id)

    @app.post("/api/sweeps/{sweep_id}/cancel")
    def cancel_sweep(sweep_id: int) -> dict:
        find_sweep(sweep_id)
        if not sweeps.cancel(sweep_id):
            raise HTTPException(409, "this sweep is not running")
        return find_sweep(sweep_id)

    @app.get("/api/sweeps/{sweep_id}/export")
    def export_sweep(sweep_id: int) -> PlainTextResponse:
        return PlainTextResponse(sweep_csv(find_sweep(sweep_id)), media_type="text/csv", headers={
            "Content-Disposition": f'attachment; filename="aero-sweep-{sweep_id}.csv"'})

    @app.delete("/api/sweeps/{sweep_id}", status_code=204)
    def delete_sweep(sweep_id: int) -> None:
        if not sweeps.delete(sweep_id):
            raise HTTPException(404, "no such sweep")

    @app.websocket("/api/runs/{run_id}/stream")
    async def stream(socket: WebSocket, run_id: str) -> None:
        """Sends each new frame as one binary message, and the run's state as JSON twice
        a second. The layout of a frame is described at Run.frame."""
        run = runs.get(run_id)
        await socket.accept()
        if run is None:
            await socket.close(code=4404, reason="no such run")
            return
        seen, ticks = -1, 0
        try:
            while runs.get(run_id) is run:
                latest = run.frame(after=seen)
                if latest is not None:
                    seen = latest[0]
                    await socket.send_bytes(latest[1])
                if ticks % 15 == 0:
                    await socket.send_json(await asyncio.to_thread(run.info))
                ticks += 1
                await asyncio.sleep(1 / 30)
            await socket.close(code=1000, reason="run deleted")
        except (WebSocketDisconnect, RuntimeError):
            return

    if WEB.is_dir():
        app.mount("/", StaticFiles(directory=WEB, html=True), name="web")
    return app
