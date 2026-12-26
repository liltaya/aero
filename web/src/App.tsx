import { useCallback, useEffect, useRef, useState } from 'react';
import { api, decodeFrame, type Experiment, type ExperimentRow, type Frame, type History, type Options, type RunInfo, type Spec, type Sweep, type SweepRow } from './api';
import { FIELDS, type FieldKey } from './colour';
import { Controls } from './Controls';
import { Metrics } from './Metrics';
import { Timeline } from './Timeline';
import { Viewport } from './Viewport';

type Listener = (frame: Frame) => void;

export function App() {
  const [options, setOptions] = useState<Options | null>(null);
  const [spec, setSpec] = useState<Spec | null>(null);
  const [run, setRun] = useState<RunInfo | null>(null);
  const [mask, setMask] = useState<Uint8Array | null>(null);
  const [history, setHistory] = useState<History | null>(null);
  const [experiments, setExperiments] = useState<ExperimentRow[]>([]);
  const [compared, setCompared] = useState<Experiment[]>([]);
  const [field, setField] = useState<FieldKey>('vorticity');
  const [scale, setScale] = useState(1);
  const [tracers, setTracers] = useState(() => !matchMedia('(prefers-reduced-motion: reduce)').matches);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [sweeps, setSweeps] = useState<SweepRow[]>([]);
  const [shownSweep, setShownSweep] = useState<Sweep | null>(null);

  const listeners = useRef(new Set<Listener>());
  const socket = useRef<WebSocket | null>(null);
  const runId = useRef<string | null>(null);
  const started = useRef(false);

  const subscribe = useCallback((listener: Listener) => {
    listeners.current.add(listener);
    return () => void listeners.current.delete(listener);
  }, []);

  const guard = useCallback(async (action: () => Promise<void>) => {
    try {
      setError(null);
      await action();
    } catch (problem) {
      setError(problem instanceof Error ? problem.message : String(problem));
    }
  }, []);

  const build = useCallback(
    async (next: Spec) => {
      setBusy(true);
      await guard(async () => {
        // The new tunnel is built first, so a refused request leaves the current one alone.
        const info = await api.create(next);
        const previous = runId.current;
        runId.current = info.id;
        socket.current?.close();
        if (previous) void api.remove(previous).catch(() => undefined);
        setMask(await api.mask(info.id));
        setRun(info);
        setHistory(null);
        const stream = new WebSocket(api.streamUrl(info.id));
        stream.binaryType = 'arraybuffer';
        stream.onmessage = (message) => {
          if (runId.current !== info.id) return;
          if (typeof message.data === 'string') setRun(JSON.parse(message.data) as RunInfo);
          else {
            const frame = decodeFrame(message.data as ArrayBuffer);
            for (const listener of listeners.current) listener(frame);
          }
        };
        stream.onclose = (event) => {
          if (runId.current === info.id && event.code !== 1000) setError('The connection to the service was lost. Is it still running?');
        };
        socket.current = stream;
      });
      setBusy(false);
    },
    [guard],
  );

  // On load: read the options, clear runs left by an earlier page, build the default tunnel.
  useEffect(() => {
    if (started.current) return;
    started.current = true;
    void guard(async () => {
      const loaded = await api.options();
      setOptions(loaded);
      setSpec(loaded.defaults);
      setExperiments(await api.experiments());
      setSweeps(await api.sweeps());
      const left = await fetch('/api/runs').then((r) => r.json() as Promise<RunInfo[]>);
      await Promise.all(left.map((r) => api.remove(r.id).catch(() => undefined)));
      await build(loaded.defaults);
    });
  }, [build, guard]);

  // The force history is read once a second while there is something new.
  const steps = run?.steps ?? 0;
  const id = run?.id;
  useEffect(() => {
    if (!id) return;
    let live = true;
    void api.history(id).then((h) => live && setHistory(h)).catch(() => undefined);
    return () => {
      live = false;
    };
  }, [id, Math.floor(steps / 50)]);

  // While a sweep runs, its progress and the open sweep are read once a second.
  const sweeping = sweeps.some((s) => s.state === 'running');
  const shownId = shownSweep?.id;
  useEffect(() => {
    if (!sweeping) return;
    const timer = setInterval(() => {
      void api.sweeps().then(setSweeps).catch(() => undefined);
      if (shownId !== undefined) void api.sweep(shownId).then(setShownSweep).catch(() => undefined);
    }, 1000);
    return () => clearInterval(timer);
  }, [sweeping, shownId]);
  const refreshSweeps = async (show?: number | null) => {
    setSweeps(await api.sweeps());
    if (show === null) setShownSweep(null);
    else if (show !== undefined) setShownSweep(await api.sweep(show));
  };

  const act = (action: (id: string) => Promise<RunInfo>) => () => {
    if (run) void guard(async () => setRun(await action(run.id)));
  };
  const dirty = !!run && !!spec && JSON.stringify(run.spec) !== JSON.stringify(spec);
  const def = FIELDS[field];

  if (!options || !spec) {
    return (
      <main className="loading">
        <h1>AERO</h1>
        <p role="status">{error ?? 'Connecting to the service…'}</p>
        {error && <p>Start it with <code>python -m aero.service</code> and reload this page.</p>}
      </main>
    );
  }

  return (
    <div className="app">
      <header className="toolbar">
        <h1>
          AERO <span>flow laboratory</span>
        </h1>
        <div className="group" role="group" aria-label="Run">
          {run?.state === 'running' ? (
            <button className="primary" onClick={act(api.pause)}>
              Pause
            </button>
          ) : (
            <button className="primary" onClick={act(api.start)} disabled={!run || run.state === 'diverged'}>
              Run
            </button>
          )}
          <button onClick={act((i) => api.step(i, 100))} disabled={!run || run.state !== 'paused'}>
            Step 100
          </button>
          <button onClick={() => run && void build(run.spec)} disabled={!run || busy}>
            Restart
          </button>
        </div>
        <div className="group segmented" role="radiogroup" aria-label="Field shown">
          {(Object.keys(FIELDS) as FieldKey[]).map((key) => (
            <button key={key} role="radio" aria-checked={field === key} onClick={() => setField(key)}>
              {FIELDS[key].label}
            </button>
          ))}
        </div>
        <label className="inline">
          <span>Colour range</span>
          <select value={scale} onChange={(e) => setScale(Number(e.target.value))} aria-label={`Colour range of ${def.label}`}>
            <option value={0.5}>half</option>
            <option value={1}>standard</option>
            <option value={2}>double</option>
          </select>
        </label>
        <label className="inline check">
          <input type="checkbox" checked={tracers} onChange={(e) => setTracers(e.target.checked)} />
          <span>Tracers</span>
        </label>
        <div className="group export" role="group" aria-label="Export">
          <span>Export</span>
          {(['csv', 'json', 'vtk'] as const).map((format) => (
            <a
              key={format}
              className={!run || run.state === 'running' ? 'disabled' : undefined}
              aria-disabled={!run || run.state === 'running'}
              title={run?.state === 'running' ? 'Pause the run first, so the file is one step' : undefined}
              href={run && run.state !== 'running' ? api.exportUrl(run.id, format) : undefined}
            >
              {format.toUpperCase()}
            </a>
          ))}
        </div>
      </header>

      <Controls options={options} spec={spec} onChange={setSpec} onBuild={() => void build(spec)} busy={busy} dirty={dirty} />
      <main className="centre">
        {error && (
          <p className="alert" role="alert">
            {error}
          </p>
        )}
        <Viewport run={run} mask={mask} subscribe={subscribe} field={field} scale={scale} tracers={tracers} />
      </main>
      <Metrics run={run} />
      <Timeline
        run={run}
        history={history}
        experiments={experiments}
        compared={compared}
        onSave={(name) =>
          guard(async () => {
            if (!run) return;
            await api.save(run.id, name);
            setExperiments(await api.experiments());
          })
        }
        onCompare={(experimentId, on) =>
          void guard(async () => {
            if (!on) return setCompared((list) => list.filter((e) => e.id !== experimentId));
            const loaded = await api.experiment(experimentId);
            setCompared((list) => [...list.filter((e) => e.id !== experimentId), loaded]);
          })
        }
        onDelete={(experimentId) =>
          void guard(async () => {
            await api.removeExperiment(experimentId);
            setCompared((list) => list.filter((e) => e.id !== experimentId));
            setExperiments(await api.experiments());
          })
        }
        spec={spec}
        sweeps={sweeps}
        shownSweep={shownSweep}
        onStartSweep={async (request) => {
          let ok = false;
          await guard(async () => {
            const started = await api.startSweep(request);
            await refreshSweeps(started.id);
            ok = true;
          });
          return ok;
        }}
        onShowSweep={(sweepId) => void guard(() => refreshSweeps(sweepId))}
        onCancelSweep={(sweepId) =>
          void guard(async () => {
            await api.cancelSweep(sweepId);
            await refreshSweeps(shownSweep?.id);
          })
        }
        onDeleteSweep={(sweepId) =>
          void guard(async () => {
            await api.removeSweep(sweepId);
            await refreshSweeps(shownSweep?.id === sweepId ? null : undefined);
          })
        }
      />
    </div>
  );
}
