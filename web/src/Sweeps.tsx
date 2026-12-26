import { useState } from 'react';
import { api, type Spec, type Sweep, type SweepParameter, type SweepRequest, type SweepRow } from './api';
import { num } from './format';

interface Props {
  spec: Spec;
  sweeps: SweepRow[];
  shown: Sweep | null;
  onStart: (request: SweepRequest) => Promise<boolean>;
  onShow: (id: number | null) => void;
  onCancel: (id: number) => void;
  onDelete: (id: number) => void;
}

const PARAMETERS: { key: SweepParameter; label: string; values: string }[] = [
  { key: 'reynolds', label: 'Reynolds number', values: '60, 80, 100, 150, 200' },
  { key: 'angle', label: 'Angle of attack', values: '0, 4, 8, 12' },
  { key: 'cells', label: 'Cells per length', values: '16, 24, 32, 48' },
  { key: 'velocity_lb', label: 'Lattice velocity', values: '0.04, 0.06, 0.08, 0.1' },
];

/** "60, 80 100" to numbers; null if anything in it is not a number. */
export function parseValues(text: string): number[] | null {
  const parts = text.split(/[\s,;]+/).filter(Boolean);
  const values = parts.map(Number);
  return parts.length >= 1 && values.every(Number.isFinite) ? values : null;
}

const STATE = { running: 'running', done: 'done', cancelled: 'cancelled', interrupted: 'interrupted by a restart' };

export function Sweeps({ spec, sweeps, shown, onStart, onShow, onCancel, onDelete }: Props) {
  const [parameter, setParameter] = useState<SweepParameter>('reynolds');
  const [text, setText] = useState(PARAMETERS[0]!.values);
  const [duration, setDuration] = useState(60);
  const values = parseValues(text);
  const hasAngle = spec.body.kind === 'aerofoil';
  const busy = sweeps.some((s) => s.state === 'running');
  const chosen = PARAMETERS.find((p) => p.key === parameter)!;

  return (
    <div className="sweeps">
      <form
        onSubmit={async (event) => {
          event.preventDefault();
          if (!values) return;
          await onStart({ name: `${chosen.label}: ${values.join(', ')}`, spec, parameter, values, duration });
        }}
      >
        <label>
          <span>Vary</span>
          <select
            value={parameter}
            onChange={(e) => {
              const next = PARAMETERS.find((p) => p.key === e.target.value)!;
              setParameter(next.key);
              setText(next.values);
            }}
          >
            {PARAMETERS.filter((p) => p.key !== 'angle' || hasAngle).map((p) => (
              <option key={p.key} value={p.key}>
                {p.label}
              </option>
            ))}
          </select>
        </label>
        <label className="wide">
          <span>Values</span>
          <input value={text} aria-invalid={!values} onChange={(e) => setText(e.target.value)} />
        </label>
        <label className="narrow">
          <span>Time each, L / U</span>
          <input type="number" min={5} max={500} value={duration} onChange={(e) => setDuration(Number(e.target.value) || 60)} />
        </label>
        <button type="submit" disabled={!values || values.length < 2 || busy}>
          Start sweep
        </button>
      </form>
      <small className="note">
        Uses the values in the left panel for everything else. Cases run one after another, each from rest, and share
        the processor with the tunnel on screen.
      </small>

      {sweeps.length > 0 && (
        <table>
          <thead>
            <tr>
              <th scope="col">Sweep</th>
              <th scope="col">Cases</th>
              <th scope="col">State</th>
              <th scope="col" />
            </tr>
          </thead>
          <tbody>
            {sweeps.map((s) => (
              <tr key={s.id} className={shown?.id === s.id ? 'selected' : undefined}>
                <td title={s.name}>{s.name}</td>
                <td>
                  {s.done} of {s.total}
                </td>
                <td>{STATE[s.state]}</td>
                <td className="actions">
                  <button type="button" className="quiet" aria-pressed={shown?.id === s.id} onClick={() => onShow(shown?.id === s.id ? null : s.id)}>
                    {shown?.id === s.id ? 'Hide' : 'Show'}
                  </button>
                  <a className="quiet" href={api.sweepCsvUrl(s.id)}>
                    CSV
                  </a>
                  {s.state === 'running' ? (
                    <button type="button" className="quiet" onClick={() => onCancel(s.id)}>
                      Cancel
                    </button>
                  ) : (
                    <button type="button" className="quiet" aria-label={`Delete sweep ${s.name}`} onClick={() => onDelete(s.id)}>
                      Delete
                    </button>
                  )}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      )}

      {shown && (
        <table data-testid="sweep-cases">
          <thead>
            <tr>
              <th scope="col">{shown.label}</th>
              <th scope="col">Mean drag</th>
              <th scope="col">Mean lift</th>
              <th scope="col">Lift amplitude</th>
              <th scope="col">St</th>
              <th scope="col">Case</th>
            </tr>
          </thead>
          <tbody>
            {shown.cases.map((c) => (
              <tr key={c.value}>
                <td>{num(c.value, 4)}</td>
                <td>{num(c.drag_mean)}</td>
                <td>{num(c.lift_mean)}</td>
                <td>{num(c.lift_amplitude)}</td>
                <td>{c.strouhal == null ? (c.state === 'done' ? 'not periodic' : 'n/a') : num(c.strouhal)}</td>
                <td title={c.reason ?? c.warnings?.join(', ')}>
                  {c.state === 'running' ? `running, ${Math.round((c.progress ?? 0) * 100)} %` : c.state}
                  {c.state === 'done' && c.warnings && c.warnings.length > 0 && ` (${c.warnings.length} warnings)`}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </div>
  );
}
