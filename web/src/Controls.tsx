import type { Options, Spec } from './api';

interface Props {
  options: Options;
  spec: Spec;
  onChange: (spec: Spec) => void;
  onBuild: () => void;
  busy: boolean;
  dirty: boolean;
}

const REYNOLDS = [20, 40, 100, 150, 200, 400, 1000];

function Field({ label, hint, children }: { label: string; hint?: string; children: React.ReactNode }) {
  return (
    <label className="control">
      <span>{label}</span>
      {children}
      {hint && <small>{hint}</small>}
    </label>
  );
}

export function Controls({ options, spec, onChange, onBuild, busy, dirty }: Props) {
  const set = (patch: Partial<Spec>) => onChange({ ...spec, ...patch });
  const body = options.bodies.find((b) => b.kind === spec.body.kind);
  const number = (value: string, fallback: number) => (Number.isFinite(Number(value)) && value !== '' ? Number(value) : fallback);

  return (
    <form
      className="controls"
      aria-label="Tunnel parameters"
      onSubmit={(event) => {
        event.preventDefault();
        onBuild();
      }}
    >
      <h2>Body</h2>
      <Field label="Shape" hint={body ? `Reynolds number and coefficients refer to its ${body.reference}.` : undefined}>
        <select
          value={spec.body.kind}
          onChange={(e) => {
            const kind = e.target.value as Spec['body']['kind'];
            // A thin section needs more cells to be more than a line.
            set({ body: { ...spec.body, kind }, cells: kind === 'aerofoil' ? Math.max(spec.cells, 48) : spec.cells });
          }}
        >
          {options.bodies.map((b) => (
            <option key={b.kind} value={b.kind}>
              {b.label}
            </option>
          ))}
        </select>
      </Field>
      {spec.body.kind === 'aerofoil' && (
        <div className="pair">
          <Field label="NACA digits">
            <input
              value={spec.body.naca}
              inputMode="numeric"
              maxLength={4}
              pattern="\d{4}"
              onChange={(e) => set({ body: { ...spec.body, naca: e.target.value } })}
            />
          </Field>
          <Field label="Angle of attack, °">
            <input
              type="number"
              min={-30}
              max={30}
              step={1}
              value={spec.body.angle}
              onChange={(e) => set({ body: { ...spec.body, angle: number(e.target.value, 0) } })}
            />
          </Field>
        </div>
      )}

      <h2>Flow</h2>
      <Field label="Reynolds number">
        <input
          type="number"
          min={1}
          max={20000}
          step="any"
          value={spec.reynolds}
          onChange={(e) => set({ reynolds: number(e.target.value, spec.reynolds) })}
        />
      </Field>
      <div className="chips" role="group" aria-label="Common Reynolds numbers">
        {REYNOLDS.map((re) => (
          <button type="button" key={re} aria-pressed={spec.reynolds === re} onClick={() => set({ reynolds: re })}>
            {re}
          </button>
        ))}
      </div>
      <Field label="Start" hint="A gradual start avoids the pressure waves a sudden one sends through the tunnel.">
        <select value={spec.ramp === 0 ? 'sudden' : 'gradual'} onChange={(e) => set({ ramp: e.target.value === 'sudden' ? 0 : null })}>
          <option value="gradual">gradual, inlet speeds up from rest</option>
          <option value="sudden">sudden, full speed at step 0</option>
        </select>
      </Field>
      <Field label="Initial disturbance" hint="A weak vortex behind the body, so a symmetric wake does not wait for rounding errors before it sheds.">
        <select value={spec.disturbance} onChange={(e) => set({ disturbance: Number(e.target.value) })}>
          <option value={0}>none</option>
          <option value={0.02}>2 % of the inlet velocity</option>
          <option value={0.05}>5 % of the inlet velocity</option>
        </select>
      </Field>

      <h2>Grid</h2>
      <Field label="Cells per length" hint="More cells: more accurate, slower.">
        <select value={spec.cells} onChange={(e) => set({ cells: Number(e.target.value) })}>
          {[16, 24, 32, 48, 64].map((c) => (
            <option key={c} value={c}>
              {c}
            </option>
          ))}
        </select>
      </Field>
      <Field label="Body surface" hint="Interpolated: the surface is where the outline really is. Staircase: it follows the cells.">
        <select value={spec.surface} onChange={(e) => set({ surface: e.target.value as Spec['surface'] })}>
          <option value="interpolated">interpolated</option>
          <option value="staircase">staircase</option>
        </select>
      </Field>
      <Field label="Lattice velocity" hint="Lower: less compressibility error, more steps per second of flow.">
        <select value={spec.velocity_lb} onChange={(e) => set({ velocity_lb: Number(e.target.value) })}>
          {[0.04, 0.06, 0.08, 0.1, 0.15].map((v) => (
            <option key={v} value={v}>
              {v}
            </option>
          ))}
        </select>
      </Field>
      <div className="pair">
        <Field label="Tunnel height, L">
          <input type="number" min={3} max={30} step={1} value={spec.height} onChange={(e) => set({ height: number(e.target.value, spec.height) })} />
        </Field>
        <Field label="Behind the body, L">
          <input type="number" min={4} max={60} step={1} value={spec.downstream} onChange={(e) => set({ downstream: number(e.target.value, spec.downstream) })} />
        </Field>
      </div>

      <h2>Physical scale</h2>
      <div className="pair">
        <Field label="Fluid">
          <select value={spec.fluid} onChange={(e) => set({ fluid: e.target.value as Spec['fluid'] })}>
            {Object.entries(options.fluids).map(([key, label]) => (
              <option key={key} value={key}>
                {label}
              </option>
            ))}
          </select>
        </Field>
        <Field label="Length L, m">
          <input type="number" min={0.001} max={100} step="any" value={spec.length_m} onChange={(e) => set({ length_m: number(e.target.value, spec.length_m) })} />
        </Field>
      </div>

      <button className="primary" type="submit" disabled={busy}>
        {busy ? 'Building…' : dirty ? 'Build tunnel with these values' : 'Rebuild tunnel'}
      </button>
      {dirty && <small className="note">The view still shows the previous tunnel.</small>}
    </form>
  );
}
