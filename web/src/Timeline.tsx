import { useState } from 'react';
import type { Experiment, ExperimentRow, History, RunInfo, Spec, Sweep, SweepRequest, SweepRow } from './api';
import { Chart, type Series } from './Chart';
import { num } from './format';
import { Sweeps } from './Sweeps';

interface Props {
  run: RunInfo | null;
  history: History | null;
  experiments: ExperimentRow[];
  compared: Experiment[];
  onSave: (name: string) => Promise<void>;
  onCompare: (id: number, on: boolean) => void;
  onDelete: (id: number) => void;
  spec: Spec;
  sweeps: SweepRow[];
  shownSweep: Sweep | null;
  onStartSweep: (request: SweepRequest) => Promise<boolean>;
  onShowSweep: (id: number | null) => void;
  onCancelSweep: (id: number) => void;
  onDeleteSweep: (id: number) => void;
}

const CURRENT = '#3ad0e6';
const OTHERS = ['#8b9dff', '#e0a43a', '#c58af9'];

export function Timeline(props: Props) {
  const { run, history, experiments, compared, onSave, onCompare, onDelete, shownSweep } = props;
  const [name, setName] = useState('');
  const [tab, setTab] = useState<'experiments' | 'sweeps'>('experiments');

  // One line through the cases of a sweep that have the value asked for.
  const across = (key: 'drag_mean' | 'lift_mean' | 'strouhal'): Series[] => {
    const cases = (shownSweep?.cases ?? []).filter((c) => typeof c[key] === 'number').sort((a, b) => a.value - b.value);
    return [{ name: shownSweep?.name ?? '', colour: CURRENT, x: cases.map((c) => c.value), y: cases.map((c) => c[key] as number) }];
  };
  const second = shownSweep?.parameter === 'angle' ? ('lift_mean' as const) : ('strouhal' as const);
  const series = (key: 'drag' | 'lift'): Series[] => [
    { name: 'this run', colour: CURRENT, x: history?.time ?? [], y: history?.[key] ?? [] },
    ...compared.map((e, i) => ({
      name: e.name,
      colour: OTHERS[i % OTHERS.length]!,
      dashed: true,
      x: e.history.time,
      y: e.history[key],
    })),
  ];

  return (
    <section className="timeline" aria-label="Force history and saved experiments">
      {shownSweep ? (
        <>
          <Chart title="Mean drag coefficient" xLabel={shownSweep.label} series={across('drag_mean')} mode="points" />
          <Chart
            title={second === 'lift_mean' ? 'Mean lift coefficient' : 'Strouhal number'}
            xLabel={shownSweep.label}
            series={across(second)}
            mode="points"
          />
        </>
      ) : (
        <>
          <Chart title="Drag coefficient" xLabel="time in L / U" series={series('drag')} />
          <Chart title="Lift coefficient" xLabel="time in L / U" series={series('lift')} />
        </>
      )}
      <div className="side">
        <div className="tabs" role="tablist" aria-label="Saved work">
          <button role="tab" aria-selected={tab === 'experiments'} onClick={() => setTab('experiments')}>
            Experiments
          </button>
          <button role="tab" aria-selected={tab === 'sweeps'} onClick={() => setTab('sweeps')}>
            Sweeps
          </button>
        </div>
        {tab === 'sweeps' && (
          <Sweeps
            spec={props.spec}
            sweeps={props.sweeps}
            shown={shownSweep}
            onStart={props.onStartSweep}
            onShow={props.onShowSweep}
            onCancel={props.onCancelSweep}
            onDelete={props.onDeleteSweep}
          />
        )}
        {tab === 'experiments' && (
      <div className="experiments">
        <form
          onSubmit={async (event) => {
            event.preventDefault();
            if (!name.trim()) return;
            await onSave(name.trim());
            setName('');
          }}
        >
          <label>
            <span>Save this run as</span>
            <input value={name} maxLength={80} placeholder="cylinder, Re 150" onChange={(e) => setName(e.target.value)} />
          </label>
          <button type="submit" disabled={!run || !name.trim()}>
            Save experiment
          </button>
        </form>
        {experiments.length === 0 ? (
          <p className="empty">Saved experiments appear here and can be laid over the charts.</p>
        ) : (
          <table>
            <thead>
              <tr>
                <th scope="col">Compare</th>
                <th scope="col">Name</th>
                <th scope="col">Re</th>
                <th scope="col">Mean drag</th>
                <th scope="col">St</th>
                <th scope="col" />
              </tr>
            </thead>
            <tbody>
              {experiments.map((e) => {
                const on = compared.some((c) => c.id === e.id);
                return (
                  <tr key={e.id}>
                    <td>
                      <input
                        type="checkbox"
                        checked={on}
                        disabled={!on && compared.length >= OTHERS.length}
                        aria-label={`Compare ${e.name}`}
                        onChange={(event) => onCompare(e.id, event.target.checked)}
                      />
                    </td>
                    <td title={`${e.body}, ${e.cells} cells per length, saved ${e.saved_at}`}>{e.name}</td>
                    <td>{num(e.reynolds, 4)}</td>
                    <td>{num(e.summary.drag_mean)}</td>
                    <td>{e.summary.strouhal === null ? 'n/a' : num(e.summary.strouhal)}</td>
                    <td>
                      <button type="button" className="quiet" aria-label={`Delete ${e.name}`} onClick={() => onDelete(e.id)}>
                        Delete
                      </button>
                    </td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        )}
      </div>
        )}
      </div>
    </section>
  );
}
