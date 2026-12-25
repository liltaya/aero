import { useState } from 'react';
import type { Experiment, ExperimentRow, History, RunInfo } from './api';
import { Chart, type Series } from './Chart';
import { num } from './format';

interface Props {
  run: RunInfo | null;
  history: History | null;
  experiments: ExperimentRow[];
  compared: Experiment[];
  onSave: (name: string) => Promise<void>;
  onCompare: (id: number, on: boolean) => void;
  onDelete: (id: number) => void;
}

const CURRENT = '#3ad0e6';
const OTHERS = ['#8b9dff', '#e0a43a', '#c58af9'];

export function Timeline({ run, history, experiments, compared, onSave, onCompare, onDelete }: Props) {
  const [name, setName] = useState('');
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
      <Chart title="Drag coefficient" series={series('drag')} />
      <Chart title="Lift coefficient" series={series('lift')} />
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
    </section>
  );
}
