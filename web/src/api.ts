// Types and calls for the Python service. Nothing here invents data: every number the
// interface shows arrives through one of these functions.

export type BodyKind = 'cylinder' | 'square' | 'plate' | 'aerofoil' | 'vehicle' | 'polygon';

export interface Body {
  kind: BodyKind;
  naca: string;
  angle: number;
  points: [number, number][] | null;
}

export interface Spec {
  body: Body;
  reynolds: number;
  cells: number;
  velocity_lb: number;
  upstream: number;
  downstream: number;
  height: number;
  disturbance: number;
  ramp: number | null;
  surface: 'interpolated' | 'staircase';
  length_m: number;
  fluid: 'air' | 'water';
  threads: number;
}

export interface Summary {
  samples: number;
  window: [number, number] | null;
  drag_mean: number | null;
  lift_mean: number | null;
  lift_amplitude: number | null;
  strouhal: number | null;
  periods: number;
}

export interface Warning {
  code: string;
  text: string;
}

export interface RunInfo {
  id: string;
  state: 'paused' | 'running' | 'diverged';
  spec: Spec;
  grid: [number, number];
  fluid_cells: number;
  cut_links: number;
  steps: number;
  time: number;
  inlet: number;
  ramp_time: number;
  reference: string;
  relaxation_time: number;
  mach: number;
  cell_reynolds: number;
  blockage: number;
  warnings: Warning[];
  drag: number | null;
  lift: number | null;
  max_speed: number;
  mass_change: number;
  updates_per_second: number;
  physical: {
    fluid: string;
    velocity: number;
    cell: number;
    step: number;
    force_per_coefficient: number;
  };
  summary: Summary;
}

export interface History {
  steps: number[];
  time: number[];
  drag: number[];
  lift: number[];
}

export interface ExperimentRow {
  id: number;
  name: string;
  saved_at: string;
  body: BodyKind;
  reynolds: number;
  cells: number;
  steps: number;
  time: number;
  summary: Summary;
}

export interface Experiment {
  id: number;
  name: string;
  saved_at: string;
  info: RunInfo;
  history: History;
}

export type SweepParameter = 'reynolds' | 'angle' | 'cells' | 'velocity_lb';

export interface SweepCase extends Partial<Summary> {
  value: number;
  state: 'pending' | 'running' | 'done' | 'diverged' | 'refused';
  progress?: number;
  reason?: string;
  steps?: number;
  grid?: [number, number];
  warnings?: string[];
}

export interface Sweep {
  id: number;
  name: string;
  created_at: string;
  parameter: SweepParameter;
  label: string;
  duration: number;
  state: 'running' | 'done' | 'cancelled' | 'interrupted';
  cases: SweepCase[];
}

export interface SweepRow {
  id: number;
  name: string;
  parameter: SweepParameter;
  label: string;
  state: Sweep['state'];
  done: number;
  total: number;
}

export interface SweepRequest {
  name: string;
  spec: Spec;
  parameter: SweepParameter;
  values: number[];
  duration: number;
}

export interface Options {
  bodies: { kind: BodyKind; label: string; reference: string }[];
  fluids: Record<string, string>;
  max_cells: number;
  defaults: Spec;
}

export interface Frame {
  nx: number;
  ny: number;
  steps: number;
  ux: Float32Array;
  uy: Float32Array;
  density: Float32Array;
  vorticity: Float32Array;
}

const HEADER = 24;

/** Layout is documented in docs/service.md. Throws on anything that is not a frame. */
export function decodeFrame(buffer: ArrayBuffer): Frame {
  if (buffer.byteLength < HEADER) throw new Error('frame is shorter than its header');
  const view = new DataView(buffer);
  const magic = String.fromCharCode(view.getUint8(0), view.getUint8(1), view.getUint8(2), view.getUint8(3));
  const version = view.getUint32(4, true);
  if (magic !== 'AERO' || version !== 1) throw new Error('not an AERO frame of version 1');
  const nx = view.getUint32(8, true);
  const ny = view.getUint32(12, true);
  const steps = Number(view.getBigInt64(16, true));
  const cells = nx * ny;
  if (buffer.byteLength !== HEADER + 4 * 4 * cells) throw new Error('frame has the wrong length');
  const field = (k: number) => new Float32Array(buffer, HEADER + 4 * cells * k, cells);
  return { nx, ny, steps, ux: field(0), uy: field(1), density: field(2), vorticity: field(3) };
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const response = await fetch(path, init);
  if (!response.ok) {
    let reason = `${response.status} ${response.statusText}`;
    try {
      const body = (await response.json()) as { detail?: unknown };
      if (typeof body.detail === 'string') reason = body.detail;
      else if (Array.isArray(body.detail)) {
        reason = body.detail.map((d: { msg?: string }) => d.msg ?? '').join(' ');
      }
    } catch {
      // keep the status line
    }
    throw new Error(reason);
  }
  return response.status === 204 ? (undefined as T) : ((await response.json()) as T);
}

const post = (body?: unknown): RequestInit => ({
  method: 'POST',
  headers: { 'content-type': 'application/json' },
  body: body === undefined ? undefined : JSON.stringify(body),
});

export const api = {
  options: () => request<Options>('/api/options'),
  create: (spec: Spec) => request<RunInfo>('/api/runs', post(spec)),
  remove: (id: string) => request<void>(`/api/runs/${id}`, { method: 'DELETE' }),
  start: (id: string) => request<RunInfo>(`/api/runs/${id}/start`, post()),
  pause: (id: string) => request<RunInfo>(`/api/runs/${id}/pause`, post()),
  step: (id: string, steps: number) => request<RunInfo>(`/api/runs/${id}/step`, post({ steps })),
  history: (id: string) => request<History>(`/api/runs/${id}/history?limit=1500`),
  mask: async (id: string) => {
    const response = await fetch(`/api/runs/${id}/mask`);
    if (!response.ok) throw new Error('the mask could not be loaded');
    return new Uint8Array(await response.arrayBuffer());
  },
  save: (id: string, name: string) => request<Experiment>(`/api/runs/${id}/save`, post({ name })),
  experiments: () => request<ExperimentRow[]>('/api/experiments'),
  experiment: (id: number) => request<Experiment>(`/api/experiments/${id}`),
  removeExperiment: (id: number) => request<void>(`/api/experiments/${id}`, { method: 'DELETE' }),
  sweeps: () => request<SweepRow[]>('/api/sweeps'),
  sweep: (id: number) => request<Sweep>(`/api/sweeps/${id}`),
  startSweep: (body: SweepRequest) => request<Sweep>('/api/sweeps', post(body)),
  cancelSweep: (id: number) => request<Sweep>(`/api/sweeps/${id}/cancel`, post()),
  removeSweep: (id: number) => request<void>(`/api/sweeps/${id}`, { method: 'DELETE' }),
  sweepCsvUrl: (id: number) => `/api/sweeps/${id}/export`,
  exportUrl: (id: string, format: 'csv' | 'json' | 'vtk') => `/api/runs/${id}/export?format=${format}`,
  streamUrl: (id: string) =>
    `${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/api/runs/${id}/stream`,
};
