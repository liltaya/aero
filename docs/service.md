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
- the body as a mask of cells, with the links into it cut at the true outline
  (`surface: "staircase"` leaves the cuts out). A run reports the number of cut links;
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
| `POST /api/sweeps` | run the same tunnel for several values of one parameter; 409 while another sweep runs |
| `GET /api/sweeps`, `GET /api/sweeps/{id}` | sweeps with their cases and the progress of the running one |
| `POST /api/sweeps/{id}/cancel`, `DELETE /api/sweeps/{id}` | stop, remove |
| `GET /api/sweeps/{id}/export` | one CSV row per case |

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

## Sweeps

A sweep takes a `Spec`, the name of one parameter (`reynolds`, `angle`, `cells` or
`velocity_lb`), two to twelve values and a time per case. Each case is an ordinary run:
built from the spec with that one value changed, started from rest through its ramp,
and advanced for the given time at full inlet speed. What is kept is the summary that
run reports, so a sweep cannot show a number a single run would not. A test runs one
case by hand and compares.

- Cases run one after another. Each uses all cores, like any run.
- A case whose tunnel cannot be built is kept as `refused` with the reason, a case
  that blows up as `diverged`. The sweep goes on with the next value.
- `cells` and `velocity_lb` turn a sweep into a grid or Mach number study of one flow.
- A sweep that was running when the service stopped is marked `interrupted`.

An example, computed with the default tunnel (cylinder with interpolated surface, 24
cells per diameter, tunnel 8 diameters high) for 150 time units per case, is in
[examples/cylinder-reynolds-sweep.csv](examples/cylinder-reynolds-sweep.csv). Mean drag
runs from 1.67 at Re 60 through a minimum of 1.55 at Re 150 to 1.57 at Re 200, and the
Strouhal number rises from 0.154 to 0.213. The floor and ceiling are four diameters
from the cylinder axis, so these are values for a confined cylinder and should not be
compared with free-stream tables.

## Limits

- At most 400 000 cells per run and three runs at a time. Each run uses all cores.
- Experiments store the description, the summary and the force history (at most 2000
  points). Fields are not stored; export them as VTK if they are needed later.
- Sweeps vary one parameter. Fields of sweep cases are not kept.
