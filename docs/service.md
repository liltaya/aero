# The service

One process that owns the solver runs. It listens on `127.0.0.1` only and has no
accounts: it is meant for one person on their own machine.

    pip install -e ".[service]"
    python -m aero.service                 # http://127.0.0.1:8000, API under /api

## The tunnel

A run is described by a `Spec` (see `aero/service/scenarios.py`): body, Reynolds number,
cells per reference length, inlet velocity in lattice units, tunnel size in reference
lengths. From it the service builds:

- a uniform inlet on the left and a pressure outlet on the right;
- a floor and a ceiling that move with the stream, as in a moving-ground tunnel, so no
  boundary layer grows on them;
- the body as a mask of cells;
- an initial field: the uniform stream plus a small smooth cross-stream bump behind the
  body (2 % of the inlet velocity by default). Without it a symmetric wake only starts
  to shed once rounding errors have grown. Set `disturbance` to 0 to see that.

The Reynolds number and the force coefficients refer to one length per body: diameter,
side, plate height, chord, or the height of the car outline.

The first few hundred steps of every run show strong pressure waves, because the body
appears in a uniform stream at step 0. They leave through the outlet. Averages are taken
over the second half of a run for this reason.

## Endpoints

| Method and path | Purpose |
|---|---|
| `GET /api/options` | bodies, fluids, limits, default spec |
| `POST /api/runs` | build a tunnel; 422 with the reason if it cannot be built, 409 if three runs exist |
| `GET /api/runs`, `GET /api/runs/{id}` | state, grid, warnings, latest coefficients, summary |
| `POST /api/runs/{id}/start`, `/pause` | run continuously, stop |
| `POST /api/runs/{id}/step` | `{"steps": n}` while paused |
| `GET /api/runs/{id}/history` | time, drag and lift coefficients |
| `GET /api/runs/{id}/mask` | one byte per cell: 0 fluid, 1 body |
| `GET /api/runs/{id}/frame` | the latest fields as one binary frame |
| `WS /api/runs/{id}/stream` | every new frame as a binary message, the state as JSON twice a second |
| `GET /api/runs/{id}/export?format=csv\|json\|vtk` | force history, full record, fields for ParaView |
| `POST /api/runs/{id}/save` | store the run as a named experiment |
| `GET /api/experiments`, `GET` and `DELETE /api/experiments/{id}` | saved experiments |
| `DELETE /api/runs/{id}` | stop and free a run |

## Frame layout

Little endian. 24 bytes of header: the four characters `AERO`, version (uint32), `nx`,
`ny` (uint32), step count (int64). Then four float32 arrays of `ny * nx` values each:
x velocity, y velocity, density, vorticity. Row 0 is the bottom of the tunnel. All in
lattice units, exactly as the solver holds them. Pressure is `(density - 1) / 3`.

## What the summary means

`summary` in a run's state is computed over the second half of the recorded history:
mean drag, mean lift, half the peak-to-peak lift. A Strouhal number is given only if the
lift crosses its mean upwards at least four times and the periods agree within 5 %.
Otherwise it is `null`.

## Limits

- At most 400 000 cells per run and three runs at a time. Each run uses all cores.
- Experiments store the description, the summary and the force history (at most 2000
  points). Fields are not stored; export them as VTK if they are needed later.
- No parameter sweeps yet.
