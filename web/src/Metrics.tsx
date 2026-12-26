import type { RunInfo } from './api';
import { count, num, si } from './format';

function Row({ label, value, title }: { label: string; value: string; title?: string }) {
  return (
    <div className="row" title={title}>
      <dt>{label}</dt>
      <dd>{value}</dd>
    </div>
  );
}

const STATE = { paused: 'Paused', running: 'Running', diverged: 'Diverged' } as const;

export function Metrics({ run }: { run: RunInfo | null }) {
  if (!run) return <aside className="metrics" aria-label="Measurements" />;
  const s = run.summary;
  const drag = s.drag_mean === null ? null : s.drag_mean * run.physical.force_per_coefficient;
  return (
    <aside className="metrics" aria-label="Measurements">
      <p className={`state state-${run.state}`} role="status" data-testid="state">
        {STATE[run.state]}
      </p>
      {run.inlet < 1 && (
        <p className="note ramp" data-testid="ramp">
          Inlet at {Math.round(run.inlet * 100)} % of its speed, full speed at t = {num(run.ramp_time)}. Coefficients
          are formed with the full speed.
        </p>
      )}
      {run.state === 'diverged' && (
        <p className="alert">
          The run became unphysical at step {count(run.steps)} and was stopped. The last fields are not a solution. Use
          more cells, a lower Reynolds number or a lower lattice velocity.
        </p>
      )}

      <h2>Forces</h2>
      <dl>
        <Row label="Drag coefficient" value={num(run.drag)} />
        <Row label="Lift coefficient" value={num(run.lift)} />
        <Row
          label="Mean drag"
          value={num(s.drag_mean)}
          title={s.window ? `Average from t = ${num(s.window[0])} to ${num(s.window[1])}` : 'Needs more samples'}
        />
        <Row label="Lift amplitude" value={num(s.lift_amplitude)} title="Half the peak-to-peak lift in the same window" />
        <Row
          label="Strouhal number"
          value={s.strouhal === null ? 'not periodic' : `${num(s.strouhal)} (${s.periods} periods)`}
          title="Given only when at least three lift periods agree within 5 %"
        />
      </dl>
      <small className="note">Means cover the later half of the time at full inlet speed.</small>

      <h2>Run</h2>
      <dl>
        <Row label="Steps" value={count(run.steps)} />
        <Row label="Time, L / U" value={num(run.time, 4)} />
        <Row label="Grid" value={`${run.grid[0]} x ${run.grid[1]}`} />
        <Row
          label="Body surface"
          value={run.cut_links > 0 ? `${count(run.cut_links)} links cut` : 'staircase'}
          title="Links from a fluid cell into the body that end at its true outline"
        />
        <Row label="Cell updates per second" value={run.updates_per_second ? `${num(run.updates_per_second / 1e6)} million` : 'n/a'} />
        <Row label="Mass change" value={num(run.mass_change, 2)} title="Relative change of the fluid mass since the start; the inlet and outlet let mass through" />
      </dl>

      <h2>Numerics</h2>
      <dl>
        <Row label="Reynolds number" value={num(run.spec.reynolds, 4)} />
        <Row label="Mach number" value={num(run.mach)} />
        <Row label="Relaxation time" value={num(run.relaxation_time, 4)} title="Must stay above 0.5; close to it the run is fragile" />
        <Row label="Cell Reynolds number" value={num(run.cell_reynolds)} />
        <Row label="Blockage" value={`${num(run.blockage * 100, 2)} %`} />
        <Row label="Highest speed, U" value={num(run.max_speed)} />
      </dl>

      <h2>In {run.physical.fluid}</h2>
      <dl>
        <Row label="Inlet velocity" value={si(run.physical.velocity, 'm/s')} />
        <Row label="Cell" value={si(run.physical.cell, 'm')} />
        <Row label="Time step" value={si(run.physical.step, 's')} />
        <Row label="Mean drag per metre of span" value={drag === null ? 'n/a' : si(drag, 'N')} />
      </dl>

      {run.warnings.length > 0 && (
        <>
          <h2>Warnings</h2>
          <ul className="warnings">
            {run.warnings.map((w) => (
              <li key={w.code}>{w.text}</li>
            ))}
          </ul>
        </>
      )}
    </aside>
  );
}
