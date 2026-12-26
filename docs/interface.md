# The interface

A single page served by the service. Everything it draws is read from the solver through
the API in [service.md](service.md); the page computes nothing about the flow itself.

    cd web && npm ci && npm run build      # once; the service then serves web/dist
    python -m aero.service                 # open http://127.0.0.1:8000

For work on the page itself, `npm run dev` serves it on port 5173 and forwards `/api` to
a service on port 8000.

![The tunnel with a cylinder at Re = 150](figures/interface.png)

The picture is a screenshot taken by the end-to-end test of the running program, at
the moment the test first sees a regular shedding frequency.

## Layout

| Area | Content |
|---|---|
| Top | run, pause, 100 steps, restart; which field is shown; colour range; tracers; export |
| Left | body, Reynolds number, start, grid, tunnel size, physical scale |
| Centre | the tunnel in its true proportions, colour scale, read-out under the pointer |
| Right | state, forces, run, numerics, physical values, warnings |
| Bottom | drag and lift coefficient against time, saved experiments, sweeps |

## What is drawn

- **Fields.** Speed in units of the inlet velocity, vorticity in `U / L`, pressure
  coefficient. Each frame from the service is painted cell by cell and scaled to the
  window. Speed uses one hue from dark to light; the two signed fields use blue and
  orange around a neutral dark midpoint. Values outside the range take the end colours;
  the range can be halved or doubled.
- **Tracers.** White streaks moved through the velocity field of the latest frame by
  as many steps as the solver has advanced since the previous one. They stand still
  when the run is paused. They are labelled on the page as a way to see the velocity,
  not as a result, and can be switched off. They are off by default when the system
  asks for reduced motion.
- **Charts.** Drag and lift coefficient. The vertical range ignores the first quarter of
  the run and the extreme 2 % at either end, so the start does not flatten the rest;
  the line is clipped there, not altered.
- **Numbers.** Read from the service twice a second. A Strouhal number appears only
  when the service finds a regular period; until then the field says "not periodic".

## Behaviour worth knowing

- "Body surface" in the grid section switches between the interpolated outline and the
  staircase of cells, so the difference can be seen and measured on the same flow.
- Changing a parameter does nothing until "Build tunnel" is pressed. Until then the
  page says that the view still shows the previous tunnel.
- A tunnel that cannot be built is refused by the service and the reason is shown. The
  current tunnel is kept.
- A run that diverges is stopped by the solver. The page marks it and says that the
  last fields are not a solution.
- Saved experiments keep the force history. Up to three can be laid over the charts of
  the current run as dashed lines.
- Loading the page deletes runs left over from an earlier page.
- The Sweeps tab starts a sweep with the values of the left panel and one parameter
  varied. While a sweep is shown, the two charts plot mean drag and Strouhal number
  (mean lift for an angle sweep) against that parameter, one dot per finished case.
  Cases without a regular period have no dot in the Strouhal chart.

## Limits

- One plane section. There is no 3D view because there is no 3D solver.
- No import of outlines from files; the API accepts a polygon, the page does not offer
  it yet.
- Checked in Chrome at 1440 x 900 by the end-to-end test. Below 1100 pixels the panels
  stack; that layout has only been looked at, not tested.

## Tests

`npm test`: 21 unit tests (frame decoding, field values, colours, number formatting,
chart helpers, sweep values). `npm run e2e`: one pass through the program with the real service and
solver: build, run until the wake sheds, read the Strouhal number and mean drag, check
that the picture is not flat, export, save, compare, delete, a refused shape, and a
sweep over two Reynolds numbers.
