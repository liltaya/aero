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
- a start from rest: the inlet and the moving walls speed up along half a cosine. By
  default the ramp lasts two periods of the tunnel's lowest acoustic mode
  (`8 sqrt(3) nx` steps), which leaves that mode unexcited. `ramp: 0` starts at full
  speed instead;
- a weak vortex behind the body in the initial field (2 % of the inlet velocity by
  default). Without it a symmetric wake only starts to shed once rounding errors have
  grown. Set `disturbance` to 0 to see that.

The Reynolds number and the force coefficients refer to one length per body: diameter,
side, plate height, chord, or the height of the car outline. Coefficients are always
formed with the full inlet velocity, also during the ramp.

Why the ramp: a body that appears in a stream at full speed sends out pressure waves
of about 14 times the dynamic pressure at the default settings (the piston estimate
`2 c_s / u`). The inlet fixes the
velocity and the outlet the pressure, so both reflect them and they ring for a long
time. Measured on the default cylinder at Re 150, between 25 and 40 time units: the fast
part of the drag coefficient (what a moving average over one time unit removes) has a
standard deviation of 0.34 after a sudden start and 0.0015 after the ramp. Both starts
arrive at the same shedding frequency (Strouhal number 0.2005 and 0.2006).
`tests/test_service.py::test_the_default_start_is_quiet` keeps this true.

What remains after the ramp is a slow swing of the drag with the period of that lowest
mode (about 12 time units in the default tunnel): a standard deviation of 0.07 in the
drag coefficient between 25 and 40 time units, before shedding has started. It decays
slowly. The two-relaxation-time model has no separate control over the damping of
sound, so this is a property of the present solver and not hidden by filtering.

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

`summary` in a run's state is computed over the later half of the time at full inlet
speed:
mean drag, mean lift, half the peak-to-peak lift. A Strouhal number is given only if the
lift crosses its mean upwards at least four times and the periods agree within 5 %.
Otherwise it is `null`.

## Limits

- At most 400 000 cells per run and three runs at a time. Each run uses all cores.
- Experiments store the description, the summary and the force history (at most 2000
  points). Fields are not stored; export them as VTK if they are needed later.
- No parameter sweeps yet.
