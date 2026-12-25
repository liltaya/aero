import { useEffect, useRef, useState } from 'react';
import type { Frame, RunInfo } from './api';
import { FIELDS, fieldValue, paint, rampCss, type FieldKey } from './colour';
import { num } from './format';

interface Props {
  run: RunInfo | null;
  mask: Uint8Array | null;
  subscribe: (listener: (frame: Frame) => void) => () => void;
  field: FieldKey;
  scale: number;
  tracers: boolean;
}

interface Probe {
  left: number;
  top: number;
  x: number;
  y: number;
  value: number | null;
}

const TRACERS = 900;
const LIFETIME = 260; // frames

/** Bilinear sample of a cell-centred array at a position in cells. */
function sample(values: Float32Array, nx: number, ny: number, x: number, y: number): number {
  const fx = Math.min(Math.max(x - 0.5, 0), nx - 1.001);
  const fy = Math.min(Math.max(y - 0.5, 0), ny - 1.001);
  const i = Math.floor(fx);
  const j = Math.floor(fy);
  const a = fx - i;
  const b = fy - j;
  const at = (ii: number, jj: number) => values[jj * nx + ii] ?? 0;
  return (1 - a) * (1 - b) * at(i, j) + a * (1 - b) * at(i + 1, j) + (1 - a) * b * at(i, j + 1) + a * b * at(i + 1, j + 1);
}

export function Viewport({ run, mask, subscribe, field, scale, tracers }: Props) {
  const box = useRef<HTMLDivElement>(null);
  const canvas = useRef<HTMLCanvasElement>(null);
  const overlay = useRef<HTMLCanvasElement>(null);
  const latest = useRef<Frame | null>(null);
  const particles = useRef<Float32Array>(new Float32Array(0));
  const lastSteps = useRef(0);
  const [size, setSize] = useState({ width: 0, height: 0 });
  const [probe, setProbe] = useState<Probe | null>(null);

  const nx = run?.grid[0] ?? 1;
  const ny = run?.grid[1] ?? 1;
  const u = run?.spec.velocity_lb ?? 1;
  const n = run?.spec.cells ?? 1;
  const def = FIELDS[field];
  // The newest values, for the drawing code that lives outside React's render cycle.
  const view = useRef({ mask, def, scale, tracers, u, n });
  view.current = { mask, def, scale, tracers, u, n };

  // Fit the tunnel into the space with its true proportions.
  useEffect(() => {
    const element = box.current;
    if (!element) return;
    const fit = () => {
      const { clientWidth: w, clientHeight: h } = element;
      const width = Math.min(w, (h * nx) / ny);
      setSize({ width: Math.floor(width), height: Math.floor((width * ny) / nx) });
    };
    fit();
    const observer = new ResizeObserver(fit);
    observer.observe(element);
    return () => observer.disconnect();
  }, [nx, ny]);

  const draw = (frame: Frame, advance: boolean) => {
    const target = canvas.current;
    const { mask: solid, def: d, scale: s, tracers: showTracers, u: speed, n: cells } = view.current;
    if (!target || !solid || solid.length !== frame.nx * frame.ny) return;
    const context = target.getContext('2d');
    if (!context) return;
    const buffer = new OffscreenCanvas(frame.nx, frame.ny);
    const image = new ImageData(frame.nx, frame.ny);
    paint(image.data, frame, solid, d, s, speed, cells);
    buffer.getContext('2d')!.putImageData(image, 0, 0);
    context.imageSmoothingEnabled = true;
    context.imageSmoothingQuality = 'high';
    context.drawImage(buffer, 0, 0, target.width, target.height);

    const layer = overlay.current?.getContext('2d');
    if (!layer || !overlay.current) return;
    const { width, height } = overlay.current;
    if (!showTracers) {
      layer.clearRect(0, 0, width, height);
      return;
    }
    // Tracers move only by what the solver computed between two frames.
    const steps = advance ? Math.min(Math.max(frame.steps - lastSteps.current, 0), 400) : 0;
    lastSteps.current = frame.steps;
    if (particles.current.length !== TRACERS * 3) {
      particles.current = new Float32Array(TRACERS * 3);
      for (let k = 0; k < TRACERS; k++) particles.current[k * 3 + 2] = LIFETIME + 1;
    }
    const p = particles.current;
    layer.globalCompositeOperation = 'destination-out';
    layer.fillStyle = steps > 0 ? 'rgba(0,0,0,0.14)' : 'rgba(0,0,0,0)';
    layer.fillRect(0, 0, width, height);
    layer.globalCompositeOperation = 'source-over';
    layer.strokeStyle = 'rgba(236, 244, 250, 0.6)';
    layer.lineWidth = Math.max(1, width / 900);
    layer.beginPath();
    const sx = width / frame.nx;
    const sy = height / frame.ny;
    const parts = Math.max(1, Math.ceil(steps / 20));
    for (let k = 0; k < TRACERS; k++) {
      let x = p[k * 3]!;
      let y = p[k * 3 + 1]!;
      let age = p[k * 3 + 2]!;
      const out = x < 0.5 || x > frame.nx - 0.5 || y < 0.5 || y > frame.ny - 0.5;
      if (age > LIFETIME || out || solid[Math.floor(y) * frame.nx + Math.floor(x)]) {
        x = Math.random() * frame.nx;
        y = Math.random() * frame.ny;
        age = Math.random() * LIFETIME * 0.5;
        p[k * 3] = x; p[k * 3 + 1] = y; p[k * 3 + 2] = age;
        continue;
      }
      if (steps === 0) continue;
      const x0 = x;
      const y0 = y;
      for (let part = 0; part < parts; part++) {
        const dt = steps / parts;
        x += sample(frame.ux, frame.nx, frame.ny, x, y) * dt;
        y += sample(frame.uy, frame.nx, frame.ny, x, y) * dt;
      }
      layer.moveTo(x0 * sx, height - y0 * sy);
      layer.lineTo(x * sx, height - y * sy);
      p[k * 3] = x; p[k * 3 + 1] = y; p[k * 3 + 2] = age + 1;
    }
    layer.stroke();
  };

  useEffect(
    () => subscribe((frame) => {
      latest.current = frame;
      draw(frame, true);
    }),
    [subscribe],
  );

  // Repaint the last frame when the display settings change.
  useEffect(() => {
    if (latest.current) draw(latest.current, false);
  }, [field, scale, tracers, mask, size.width, size.height]);

  useEffect(() => {
    particles.current = new Float32Array(0);
    lastSteps.current = 0;
    latest.current = null;
  }, [run?.id]);

  const ratio = typeof devicePixelRatio === 'number' ? Math.min(devicePixelRatio, 2) : 1;

  const onMove = (event: React.MouseEvent<HTMLDivElement>) => {
    const frame = latest.current;
    const rect = event.currentTarget.getBoundingClientRect();
    const x = ((event.clientX - rect.left) / rect.width) * nx;
    const y = (1 - (event.clientY - rect.top) / rect.height) * ny;
    const cell = Math.min(ny - 1, Math.max(0, Math.floor(y))) * nx + Math.min(nx - 1, Math.max(0, Math.floor(x)));
    const inside = frame && mask && !mask[cell];
    setProbe({
      left: event.clientX - rect.left,
      top: event.clientY - rect.top,
      x: x / n,
      y: y / n,
      value: inside ? fieldValue(field, frame, cell, u, n) : null,
    });
  };

  const low = def.range[0] * (def.diverging ? scale : 1);
  const high = def.range[1] * scale;

  return (
    <section className="viewport" aria-label="Tunnel view">
      <div className="viewport-fit" ref={box}>
        {run ? (
          <div
            className="tunnel"
            style={{ width: size.width, height: size.height }}
            onMouseMove={onMove}
            onMouseLeave={() => setProbe(null)}
          >
            <canvas
              ref={canvas}
              data-testid="field"
              width={Math.max(1, Math.round(size.width * ratio))}
              height={Math.max(1, Math.round(size.height * ratio))}
              role="img"
              aria-label={`${def.label} computed by the solver, flow from left to right`}
            />
            <canvas
              ref={overlay}
              className="tracers"
              width={Math.max(1, Math.round(size.width * ratio))}
              height={Math.max(1, Math.round(size.height * ratio))}
              aria-hidden="true"
            />
            {probe && (
              <div className="probe" style={{ left: probe.left, top: probe.top }}>
                <strong>{probe.value === null ? 'body' : `${num(probe.value)} ${def.unit}`}</strong>
                <span>
                  x {num(probe.x)} L, y {num(probe.y)} L
                </span>
              </div>
            )}
          </div>
        ) : (
          <p className="empty">No tunnel yet. Choose a body on the left and build one.</p>
        )}
      </div>
      {run && (
        <footer className="legend">
          <div className="legend-scale">
            <span>{num(low)}</span>
            <i style={{ background: rampCss(def.diverging) }} />
            <span>{num(high)}</span>
            <b>
              {def.label}
              {def.unit && ` in ${def.unit}`}
            </b>
          </div>
          <p>
            Plane section, computed on {run.grid[0]} x {run.grid[1]} cells. U is the inlet velocity, L the{' '}
            {run.reference}.
            {tracers && ' White streaks are tracers carried by the computed velocity; they are a way to see it, not a result.'}
          </p>
        </footer>
      )}
    </section>
  );
}
