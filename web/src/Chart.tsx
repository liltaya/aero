import { useEffect, useRef, useState } from 'react';
import { num, robustRange } from './format';

export interface Series {
  name: string;
  colour: string;
  dashed?: boolean;
  x: number[];
  y: number[];
}

interface Props {
  title: string;
  series: Series[];
}

const PAD = { left: 46, right: 12, top: 8, bottom: 22 };

/** Value of a series at x, taken from the nearest sample at or before it. */
export function valueAt(series: Series, x: number): number | null {
  if (series.x.length === 0 || x < series.x[0]! || x > series.x[series.x.length - 1]!) return null;
  let low = 0;
  let high = series.x.length - 1;
  while (low < high) {
    const mid = (low + high + 1) >> 1;
    if (series.x[mid]! <= x) low = mid;
    else high = mid - 1;
  }
  return series.y[low] ?? null;
}

export function ticks(low: number, high: number, about: number): number[] {
  const span = high - low;
  if (!(span > 0)) return [low];
  const raw = span / about;
  const power = 10 ** Math.floor(Math.log10(raw));
  const step = [1, 2, 5, 10].map((m) => m * power).find((s) => s >= raw) ?? raw;
  const out: number[] = [];
  for (let v = Math.ceil(low / step) * step; v <= high + 1e-9 * span; v += step) out.push(Math.abs(v) < step * 1e-9 ? 0 : v);
  return out;
}

export function Chart({ title, series }: Props) {
  const host = useRef<HTMLDivElement>(null);
  const [size, setSize] = useState({ width: 300, height: 120 });
  const [hover, setHover] = useState<number | null>(null);

  useEffect(() => {
    const element = host.current;
    if (!element) return;
    const observer = new ResizeObserver(() => setSize({ width: element.clientWidth, height: element.clientHeight }));
    observer.observe(element);
    return () => observer.disconnect();
  }, []);

  const main = series[0];
  const filled = series.filter((s) => s.x.length > 1);
  const xMax = Math.max(1e-9, ...filled.map((s) => s.x[s.x.length - 1]!));
  const ranges = filled.map((s) => robustRange(s.x, s.y));
  const yLow = ranges.length ? Math.min(...ranges.map((r) => r[0])) : 0;
  const yHigh = ranges.length ? Math.max(...ranges.map((r) => r[1])) : 1;
  const w = Math.max(10, size.width - PAD.left - PAD.right);
  const h = Math.max(10, size.height - PAD.top - PAD.bottom);
  const px = (x: number) => PAD.left + (x / xMax) * w;
  const py = (y: number) => PAD.top + (1 - (y - yLow) / (yHigh - yLow)) * h;
  const path = (s: Series) => {
    const stride = Math.max(1, Math.floor(s.x.length / 1200));
    let d = '';
    for (let i = 0; i < s.x.length; i += stride) {
      const y = Math.min(yHigh + (yHigh - yLow), Math.max(yLow - (yHigh - yLow), s.y[i]!));
      d += `${d ? 'L' : 'M'}${px(s.x[i]!).toFixed(1)},${py(y).toFixed(1)}`;
    }
    return d;
  };
  const clip = `clip-${title.replace(/\W/g, '')}`;

  return (
    <figure className="chart">
      <figcaption>
        <span>
          {title} <em>against time in L / U</em>
        </span>
        {filled.length > 1 && (
          <span className="chart-legend">
            {filled.map((s) => (
              <span key={s.name}>
                <i style={{ borderTopColor: s.colour, borderTopStyle: s.dashed ? 'dashed' : 'solid' }} />
                {s.name}
              </span>
            ))}
          </span>
        )}
      </figcaption>
      <div
        className="chart-plot"
        ref={host}
        onMouseMove={(event) => {
          const rect = event.currentTarget.getBoundingClientRect();
          const x = ((event.clientX - rect.left - PAD.left) / w) * xMax;
          setHover(x >= 0 && x <= xMax && filled.length ? x : null);
        }}
        onMouseLeave={() => setHover(null)}
      >
        {filled.length === 0 ? (
          <p className="empty">Starts with the run.</p>
        ) : (
          <svg width={size.width} height={size.height} role="img" aria-label={`${title} over time`}>
            <clipPath id={clip}>
              <rect x={PAD.left} y={PAD.top} width={w} height={h} />
            </clipPath>
            {ticks(yLow, yHigh, 4).map((t) => (
              <g key={`y${t}`}>
                <line className="grid" x1={PAD.left} x2={PAD.left + w} y1={py(t)} y2={py(t)} />
                <text className="tick" x={PAD.left - 6} y={py(t) + 3.5} textAnchor="end">
                  {num(t)}
                </text>
              </g>
            ))}
            {ticks(0, xMax, 6).map((t) => (
              <text key={`x${t}`} className="tick" x={px(t)} y={size.height - 6} textAnchor="middle">
                {num(t)}
              </text>
            ))}
            <g clipPath={`url(#${clip})`}>
              {filled.map((s) => (
                <path
                  key={s.name}
                  d={path(s)}
                  fill="none"
                  stroke={s.colour}
                  strokeWidth={s === main ? 2 : 1.5}
                  strokeDasharray={s.dashed ? '5 4' : undefined}
                  strokeLinejoin="round"
                />
              ))}
            </g>
            {hover !== null && <line className="cross" x1={px(hover)} x2={px(hover)} y1={PAD.top} y2={PAD.top + h} />}
          </svg>
        )}
        {hover !== null && (
          <div className="tip" style={{ left: Math.min(px(hover) + 10, size.width - 150), top: PAD.top }}>
            <span>t = {num(hover)}</span>
            {filled.map((s) => (
              <span key={s.name}>
                <i style={{ background: s.colour }} />
                {s.name}: <strong>{num(valueAt(s, hover))}</strong>
              </span>
            ))}
          </div>
        )}
      </div>
    </figure>
  );
}
