"""The service: tunnel construction, run control, streaming, export and storage."""

import struct
import time

import numpy as np
import pytest
from fastapi.testclient import TestClient

from aero.service.app import create_app
from aero.service.scenarios import Body, Spec, build

# A sudden start (ramp 0) keeps these tests short. The gradual start has its own tests.
SMALL = {"cells": 10, "upstream": 3, "downstream": 6, "height": 5, "reynolds": 60, "ramp": 0}


@pytest.fixture
def client(tmp_path):
    with TestClient(create_app(tmp_path / "test.sqlite")) as c:
        yield c


def wait_for(condition, seconds=20.0):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        value = condition()
        if value:
            return value
        time.sleep(0.05)
    raise AssertionError("timed out")


def decode(frame: bytes):
    magic, version, nx, ny, steps = struct.unpack_from("<4sIIIq", frame)
    assert magic == b"AERO" and version == 1
    fields = np.frombuffer(frame, "<f4", offset=24).reshape(4, ny, nx)
    return steps, fields


@pytest.mark.parametrize("kind", ["cylinder", "square", "plate", "aerofoil", "vehicle"])
def test_every_body_gives_a_tunnel_with_a_body_in_it(kind):
    scenario = build(Spec(body=Body(kind=kind, naca="2412", angle=5.0), cells=16))
    mask = scenario.mask
    assert mask.shape == (scenario.solver.ny, scenario.solver.nx)
    assert mask.sum() >= 12
    # Nothing solid touches the inlet, the outlet or the far wall.
    assert not mask[:, :8].any() and not mask[:, -8:].any() and not mask[-2:].any()
    assert scenario.solver.step(50) == 50


def test_the_outline_of_a_body_is_cut_where_it_really_is():
    smooth = build(Spec(cells=16))
    stairs = build(Spec(cells=16, surface="staircase"))
    assert (smooth.mask == stairs.mask).all()
    # About nine links per cell of diameter around a circle, none for the staircase.
    assert 120 < smooth.solver.cut_links < 180 and stairs.solver.cut_links == 0
    for kind in ("aerofoil", "vehicle"):
        assert build(Spec(body=Body(kind=kind, angle=4.0), cells=32)).solver.cut_links > 50
    # The faces of the square lie on cell faces, which is the half-way rule already.
    assert build(Spec(body=Body(kind="square"), cells=32)).solver.cut_links == 0
    smooth.solver.edge_scale = stairs.solver.edge_scale = 1.0
    smooth.solver.step(400)
    stairs.solver.step(400)
    assert not smooth.solver.diverged
    assert smooth.solver.force[0] != stairs.solver.force[0]


def test_reynolds_number_fixes_the_viscosity():
    scenario = build(Spec(reynolds=200, cells=20, velocity_lb=0.05))
    assert scenario.solver.relaxation_time == pytest.approx(0.5 + 3 * 0.05 * 20 / 200)
    assert scenario.coefficient == pytest.approx(2 / (0.05**2 * 20))
    # 10 cm in air at Re 200 is 3 cm/s.
    assert scenario.scales.cell == pytest.approx(0.005)


def test_a_polygon_is_placed_and_a_bad_one_is_refused():
    wedge = Body(kind="polygon", points=[(0, -0.5), (1, 0), (0, 0.5)])
    scenario = build(Spec(body=wedge, cells=20))
    assert scenario.mask.sum() == pytest.approx(0.5 * 20 * 20, rel=0.1)
    with pytest.raises(ValueError, match="no area"):
        build(Spec(body=Body(kind="polygon", points=[(0, 0), (1, 1), (2, 2)])))
    with pytest.raises(ValueError, match="does not fit"):
        build(Spec(body=Body(kind="polygon", points=[(0, -9), (1, 0), (0, 9)])))
    with pytest.raises(ValueError, match="not a four-digit"):
        build(Spec(body=Body(kind="aerofoil", naca="2012")))


def test_requests_that_cannot_run_are_answered_with_the_reason(client):
    too_big = client.post("/api/runs", json={"cells": 96, "downstream": 60, "height": 30})
    assert too_big.status_code == 422 and "limit is 400000" in too_big.text
    assert client.post("/api/runs", json={"reynolds": -5}).status_code == 422
    thin = client.post("/api/runs", json={**SMALL, "cells": 8,
                                          "body": {"kind": "aerofoil", "naca": "0006"}})
    assert thin.status_code == 422 and "cannot be resolved" in thin.json()["detail"]
    assert client.get("/api/runs/nope").status_code == 404
    assert client.get("/api/runs").json() == []


def test_warnings_come_with_the_run(client):
    run = client.post("/api/runs", json={**SMALL, "reynolds": 5000, "velocity_lb": 0.15,
                                         "height": 3}).json()
    codes = {w["code"] for w in run["warnings"]}
    assert {"compressibility", "under-resolved", "no-turbulence-model", "blockage",
            "short-outlet"} <= codes
    assert run["state"] == "paused" and run["steps"] == 0


def test_a_run_can_be_stepped_started_and_paused(client):
    run = client.post("/api/runs", json=SMALL).json()
    url = f"/api/runs/{run['id']}"
    assert run["grid"] == [100, 50] and run["reference"] == "diameter"

    client.post(url + "/step", json={"steps": 40})
    info = wait_for(lambda: (i := client.get(url).json())["steps"] == 40 and i)
    assert info["state"] == "paused" and np.isfinite(info["drag"])

    client.post(url + "/start")
    wait_for(lambda: client.get(url).json()["steps"] > 1500)
    info = client.post(url + "/pause").json()
    steps = wait_for(lambda: (a := client.get(url).json()["steps"]) ==
                     client.get(url).json()["steps"] and a)
    time.sleep(0.2)
    assert client.get(url).json()["steps"] == steps    # really stopped
    assert client.get(url).json()["drag"] > 0          # after the start-up waves have left
    assert abs(client.get(url).json()["mass_change"]) < 0.01

    history = client.get(url + "/history").json()
    assert history["steps"] == sorted(history["steps"]) and len(history["drag"]) > 20
    assert history["time"][-1] == pytest.approx(history["steps"][-1] * 0.08 / 10)

    assert client.delete(url).status_code == 204
    assert client.get(url).status_code == 404


def test_frames_carry_the_solver_fields(client):
    run = client.post("/api/runs", json=SMALL).json()
    url = f"/api/runs/{run['id']}"
    mask = np.frombuffer(client.get(url + "/mask").content, np.uint8).reshape(50, 100)
    steps, (ux, uy, density, vorticity) = decode(client.get(url + "/frame").content)
    assert steps == 0
    assert ux[mask == 0].mean() == pytest.approx(0.08, rel=1e-6) and (ux[mask > 0] == 0).all()
    assert abs(uy).max() == pytest.approx(0.02 * 0.08, rel=0.05)     # the weak vortex

    with client.websocket_connect(url + "/stream") as socket:
        first = socket.receive()
        assert decode(first["bytes"])[0] == 0
        assert socket.receive_json()["id"] == run["id"]
        client.post(url + "/step", json={"steps": 30})
        while True:
            message = socket.receive()
            if message.get("bytes") and decode(message["bytes"])[0] == 30:
                break
    _, (ux, _, density, vorticity) = decode(client.get(url + "/frame").content)
    assert np.isfinite(vorticity).all() and abs(vorticity).max() > 0
    assert density[mask == 0].min() > 0.9 and density.max() < 1.1


def test_the_inlet_speeds_up_along_half_a_cosine(client):
    # 2.4 lengths per velocity are 2.4 * 10 / 0.08 = 300 steps.
    run = client.post("/api/runs", json={**SMALL, "ramp": 2.4}).json()
    url = f"/api/runs/{run['id']}"
    assert run["inlet"] == 0.0 and run["ramp_time"] == pytest.approx(2.4)
    _, (ux, uy, _, _) = decode(client.get(url + "/frame").content)
    # At rest except for the vortex, which has no divergence and so makes no sound.
    assert np.hypot(ux, uy).max() == pytest.approx(0.02 * 0.08, rel=0.05)
    stretch = np.gradient(ux.astype(float), axis=1)
    divergence = stretch + np.gradient(uy.astype(float), axis=0)
    core = (slice(15, 35), slice(45, 65))         # around the vortex, away from the body
    assert abs(divergence[core]).max() < 0.02 * abs(stretch[core]).max()

    client.post(url + "/step", json={"steps": 160})
    info = wait_for(lambda: (i := client.get(url).json())["steps"] == 160 and i)
    middle = 155 / 300                        # the last chunk of ten was set at step 155
    assert info["inlet"] == pytest.approx(0.5 * (1 - np.cos(np.pi * middle)), abs=0.02)
    client.post(url + "/step", json={"steps": 160})
    info = wait_for(lambda: (i := client.get(url).json())["steps"] == 320 and i)
    assert info["inlet"] == 1.0
    assert info["summary"]["window"] is None      # nothing is averaged over the start


def test_the_default_start_is_quiet(client):
    """The measured reason for the ramp: forces without the ringing of a sudden start."""
    noise = {}
    for name, ramp in (("sudden", 0), ("gradual", None)):
        run = client.post("/api/runs", json={**SMALL, "ramp": ramp}).json()
        url = f"/api/runs/{run['id']}"
        if ramp is None:
            # Two periods of the lowest acoustic mode of a tunnel 100 cells long.
            assert run["ramp_time"] == pytest.approx(round(8 * 3**0.5 * 100) * 0.08 / 10)
        client.post(url + "/step", json={"steps": 2400})
        wait_for(lambda url=url: client.get(url).json()["steps"] == 2400, 60)
        history = client.get(url + "/history").json()
        drag = np.array(history["drag"])[np.array(history["steps"]) > 1500]
        # What is left after a moving average over 20 samples is the fast part.
        smooth = np.convolve(drag, np.ones(20) / 20, mode="valid")
        noise[name] = float((drag[10:10 + len(smooth)] - smooth).std())
        client.delete(url)
    assert noise["gradual"] < 0.05 * noise["sudden"]


def test_export_in_three_formats(client):
    run = client.post("/api/runs", json=SMALL).json()
    url = f"/api/runs/{run['id']}"
    client.post(url + "/step", json={"steps": 50})
    wait_for(lambda: client.get(url).json()["steps"] == 50)

    lines = client.get(url + "/export?format=csv").text.strip().split("\n")
    assert lines[0].startswith("step,time") and len(lines) == 6
    assert lines[-1].split(",")[0] == "50"

    exported = client.get(url + "/export?format=json").json()
    assert exported["run"]["spec"]["reynolds"] == 60 and len(exported["history"]["drag"]) == 5

    vtk = client.get(url + "/export?format=vtk").content
    head, rest = vtk.split(b"VECTORS velocity float\n", 1)
    assert b"DIMENSIONS 100 50 1" in head and b"POINT_DATA 5000" in head
    velocity = np.frombuffer(rest[: 5000 * 12], ">f4").reshape(50, 100, 3)
    # In units of the inlet velocity, and the same numbers the stream carries.
    _, (ux, uy, _, _) = decode(client.get(url + "/frame").content)
    np.testing.assert_allclose(velocity[..., 0], ux / 0.08, rtol=1e-5, atol=1e-6)
    np.testing.assert_allclose(velocity[..., 1], uy / 0.08, rtol=1e-5, atol=1e-6)
    assert (velocity[..., 2] == 0).all()
    assert rest.count(b"SCALARS") == 3
    assert client.get(url + "/export?format=xml").status_code == 422

    client.post(url + "/start")
    assert client.get(url + "/export?format=csv").status_code == 409
    client.post(url + "/pause")


def test_experiments_are_stored_and_survive_a_restart(tmp_path):
    database = tmp_path / "lab.sqlite"
    with TestClient(create_app(database)) as client:
        run = client.post("/api/runs", json=SMALL).json()
        url = f"/api/runs/{run['id']}"
        client.post(url + "/step", json={"steps": 600})
        wait_for(lambda: client.get(url).json()["steps"] == 600)
        saved = client.post(url + "/save", json={"name": "  cylinder at 60  "}).json()
        assert saved["name"] == "cylinder at 60" and len(saved["history"]["drag"]) == 60
        assert client.post(url + "/save", json={"name": ""}).status_code == 422
    with TestClient(create_app(database)) as client:
        listed = client.get("/api/experiments").json()
        assert [e["name"] for e in listed] == ["cylinder at 60"]
        assert listed[0]["reynolds"] == 60 and listed[0]["steps"] == 600
        assert listed[0]["summary"]["drag_mean"] > 0      # averaged over steps 300 to 600
        one = client.get(f"/api/experiments/{listed[0]['id']}").json()
        assert one["info"]["spec"]["cells"] == 10
        assert client.delete(f"/api/experiments/{listed[0]['id']}").status_code == 204
        assert client.get("/api/experiments").json() == []
        assert client.get(f"/api/experiments/{listed[0]['id']}").status_code == 404


def test_only_a_few_runs_at_once(client):
    ids = [client.post("/api/runs", json=SMALL).json()["id"] for _ in range(3)]
    refused = client.post("/api/runs", json=SMALL)
    assert refused.status_code == 409 and "Delete one" in refused.json()["detail"]
    client.delete(f"/api/runs/{ids[0]}")
    assert client.post("/api/runs", json=SMALL).status_code == 201


def test_a_diverged_run_says_so_and_stops(client):
    run = client.post("/api/runs", json={**SMALL, "reynolds": 20000, "velocity_lb": 0.29}).json()
    url = f"/api/runs/{run['id']}"
    client.post(url + "/start")
    info = wait_for(lambda: (i := client.get(url).json())["state"] == "diverged" and i, 60)
    steps = info["steps"]
    client.post(url + "/start")
    client.post(url + "/step", json={"steps": 10})
    time.sleep(0.3)
    assert client.get(url).json()["steps"] == steps


# --- sweeps ---------------------------------------------------------------------------

# The default ramp of this small tunnel is 1386 steps, 11.09 time units.
SWEEP = {"name": "drag against Reynolds number", "spec": {**SMALL, "ramp": None},
         "parameter": "reynolds", "values": [40, 80], "duration": 10}


def finished(client, sweep_id, seconds=120.0):
    return wait_for(lambda: (s := client.get(f"/api/sweeps/{sweep_id}").json())["state"]
                    != "running" and s, seconds)


def test_a_sweep_runs_every_case_and_keeps_what_a_run_reports(client):
    started = client.post("/api/sweeps", json=SWEEP).json()
    assert started["state"] == "running" and started["label"] == "Reynolds number"
    assert [c["state"] for c in started["cases"]] in (["pending"] * 2, ["running", "pending"])
    busy = client.post("/api/sweeps", json=SWEEP)
    assert busy.status_code == 409 and "A sweep is running" in busy.json()["detail"]

    sweep = finished(client, started["id"])
    assert sweep["state"] == "done"
    low, high = sweep["cases"]
    assert (low["value"], high["value"]) == (40, 80) and low["state"] == high["state"] == "done"
    # The ramp plus ten time units at full speed: 1386 + 10 * 10 / 0.08 steps.
    assert low["steps"] == high["steps"] == 2636 and low["grid"] == [100, 50]
    assert low["relaxation_time"] == pytest.approx(0.5 + 3 * 0.08 * 10 / 40)
    # Drag of a bluff body falls with the Reynolds number in this range.
    assert low["drag_mean"] > high["drag_mean"] > 0.5

    # The same case as a single run gives the same mean: a sweep adds no numbers.
    run = client.post("/api/runs", json={**SWEEP["spec"], "reynolds": 80}).json()
    url = f"/api/runs/{run['id']}"
    client.post(url + "/step", json={"steps": 2636})
    wait_for(lambda: client.get(url).json()["steps"] == 2636)
    time.sleep(0.2)
    assert client.get(url).json()["summary"]["drag_mean"] == pytest.approx(high["drag_mean"])

    listed = client.get("/api/sweeps").json()
    assert listed[0]["done"] == listed[0]["total"] == 2 and "cases" not in listed[0]
    csv = client.get(f"/api/sweeps/{sweep['id']}/export").text.strip().split("\n")
    assert csv[0].startswith("reynolds,state,steps") and csv[1].startswith("40,done,2636,")
    assert client.delete(f"/api/sweeps/{sweep['id']}").status_code == 204
    assert client.get(f"/api/sweeps/{sweep['id']}").status_code == 404


def test_a_sweep_reports_cases_that_cannot_be_built_or_diverge(client):
    # At 8 cells a NACA 0006 section is thinner than the grid can show.
    thin = {"name": "grid study", "spec": {**SMALL, "ramp": 1.0, "body": {"kind": "aerofoil",
            "naca": "0006"}}, "parameter": "cells", "values": [8, 32], "duration": 5}
    sweep = finished(client, client.post("/api/sweeps", json=thin).json()["id"])
    refused, built = sweep["cases"]
    assert refused["state"] == "refused" and "cannot be resolved" in refused["reason"]
    assert built["state"] == "done" and built["grid"] == [320, 160]

    wild = {"name": "too fast", "spec": {**SMALL, "ramp": 0, "reynolds": 20000},
            "parameter": "velocity_lb", "values": [0.08, 0.29], "duration": 30}
    sweep = finished(client, client.post("/api/sweeps", json=wild).json()["id"])
    assert sweep["cases"][1]["state"] == "diverged" and sweep["state"] == "done"


def test_sweep_requests_are_checked_before_anything_runs(client):
    def refuse(change):
        return client.post("/api/sweeps", json={**SWEEP, **change})

    assert "must differ" in refuse({"values": [40, 40]}).text
    assert refuse({"values": [40]}).status_code == 422
    assert "angle of attack" in refuse({"parameter": "angle", "values": [0, 5]}).text
    assert "whole number" in refuse({"parameter": "cells", "values": [10, 12.5]}).text
    assert refuse({"parameter": "reynolds", "values": [40, -1]}).status_code == 422
    assert refuse({"parameter": "viscosity"}).status_code == 422
    assert client.get("/api/sweeps").json() == []


def test_a_sweep_can_be_cancelled_and_an_interrupted_one_is_marked(tmp_path):
    database = tmp_path / "lab.sqlite"
    long = {**SWEEP, "values": [40, 60, 80], "duration": 400}
    with TestClient(create_app(database)) as client:
        first = client.post("/api/sweeps", json=long).json()["id"]
        wait_for(lambda: client.get(f"/api/sweeps/{first}").json()["cases"][0].get("progress"))
        assert client.post(f"/api/sweeps/{first}/cancel").json()["id"] == first
        sweep = finished(client, first)
        assert sweep["state"] == "cancelled"
        assert [c["state"] for c in sweep["cases"]] == ["pending"] * 3
        assert client.post(f"/api/sweeps/{first}/cancel").status_code == 409
        second = client.post("/api/sweeps", json=long).json()["id"]
        wait_for(lambda: client.get(f"/api/sweeps/{second}").json()["cases"][0].get("progress"))
    # The service stopped in the middle of the second sweep.
    with TestClient(create_app(database)) as client:
        states = {s["id"]: s["state"] for s in client.get("/api/sweeps").json()}
        assert states == {first: "cancelled", second: "interrupted"}
