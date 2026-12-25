// Which quantity is drawn, in which units, and with which colours.
import type { Frame } from './api';

export type FieldKey = 'speed' | 'vorticity' | 'pressure';

export interface FieldDef {
  key: FieldKey;
  label: string;
  unit: string;
  range: [number, number];
  diverging: boolean;
}

export const FIELDS: Record<FieldKey, FieldDef> = {
  speed: { key: 'speed', label: 'Speed', unit: 'U', range: [0, 1.8], diverging: false },
  vorticity: { key: 'vorticity', label: 'Vorticity', unit: 'U / L', range: [-8, 8], diverging: true },
  pressure: { key: 'pressure', label: 'Pressure coefficient', unit: '', range: [-1.5, 1.5], diverging: true },
};

/** Value of a field in one cell, made dimensionless with inlet velocity u and length n. */
export function fieldValue(key: FieldKey, frame: Frame, cell: number, u: number, n: number): number {
  switch (key) {
    case 'speed':
      return Math.hypot(frame.ux[cell] ?? 0, frame.uy[cell] ?? 0) / u;
    case 'vorticity':
      return ((frame.vorticity[cell] ?? 0) * n) / u;
    case 'pressure':
      return ((frame.density[cell] ?? 1) - 1) / 3 / (0.5 * u * u);
  }
}

type Stop = [number, number, number];

// One hue from dark to light for magnitudes.
const SEQUENTIAL: Stop[] = [
  [10, 14, 26], [17, 44, 104], [30, 92, 214], [44, 164, 236], [140, 228, 246], [242, 253, 255],
];
// Two hues around a neutral dark midpoint for signed quantities.
const DIVERGING: Stop[] = [
  [150, 232, 248], [47, 134, 230], [22, 50, 96], [22, 25, 30], [98, 44, 18], [214, 104, 32], [255, 212, 156],
];

function ramp(stops: Stop[]): Uint8ClampedArray {
  const table = new Uint8ClampedArray(256 * 3);
  for (let i = 0; i < 256; i++) {
    const t = (i / 255) * (stops.length - 1);
    const k = Math.min(Math.floor(t), stops.length - 2);
    const a = stops[k]!;
    const b = stops[k + 1]!;
    for (let c = 0; c < 3; c++) table[i * 3 + c] = a[c]! + (b[c]! - a[c]!) * (t - k);
  }
  return table;
}

export const RAMPS = { sequential: ramp(SEQUENTIAL), diverging: ramp(DIVERGING) };
export const SOLID: Stop = [52, 58, 68];

/** Index into a ramp for a value in a range; values outside take the end colours. */
export function rampIndex(value: number, low: number, high: number): number {
  const t = (value - low) / (high - low);
  return t <= 0 ? 0 : t >= 1 ? 255 : Math.round(t * 255);
}

/** Paints a frame into RGBA pixels, top row first (the frame has row 0 at the bottom). */
export function paint(
  pixels: Uint8ClampedArray, frame: Frame, mask: Uint8Array, def: FieldDef, scale: number, u: number, n: number,
): void {
  const { nx, ny } = frame;
  const table = def.diverging ? RAMPS.diverging : RAMPS.sequential;
  const low = def.range[0] * (def.diverging ? scale : 1);
  const high = def.range[1] * scale;
  for (let y = 0; y < ny; y++) {
    const target = (ny - 1 - y) * nx * 4;
    for (let x = 0; x < nx; x++) {
      const cell = y * nx + x;
      const p = target + x * 4;
      if (mask[cell]) {
        pixels[p] = SOLID[0]; pixels[p + 1] = SOLID[1]; pixels[p + 2] = SOLID[2];
      } else {
        const i = rampIndex(fieldValue(def.key, frame, cell, u, n), low, high) * 3;
        pixels[p] = table[i]!; pixels[p + 1] = table[i + 1]!; pixels[p + 2] = table[i + 2]!;
      }
      pixels[p + 3] = 255;
    }
  }
}

export function rampCss(diverging: boolean): string {
  const stops = diverging ? DIVERGING : SEQUENTIAL;
  return `linear-gradient(90deg, ${stops.map((s) => `rgb(${s[0]},${s[1]},${s[2]})`).join(', ')})`;
}
