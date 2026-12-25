import { describe, expect, it } from 'vitest';
import { decodeFrame, type Frame } from '../src/api';
import { FIELDS, fieldValue, paint, rampIndex, RAMPS, SOLID } from '../src/colour';

/** A frame as the service packs it: header, then ux, uy, density, vorticity. */
function pack(nx: number, ny: number, steps: number, fill: (field: number, cell: number) => number): ArrayBuffer {
  const cells = nx * ny;
  const buffer = new ArrayBuffer(24 + 16 * cells);
  const view = new DataView(buffer);
  [...'AERO'].forEach((c, i) => view.setUint8(i, c.charCodeAt(0)));
  view.setUint32(4, 1, true);
  view.setUint32(8, nx, true);
  view.setUint32(12, ny, true);
  view.setBigInt64(16, BigInt(steps), true);
  const values = new Float32Array(buffer, 24);
  for (let f = 0; f < 4; f++) for (let c = 0; c < cells; c++) values[f * cells + c] = fill(f, c);
  return buffer;
}

describe('decodeFrame', () => {
  it('reads the header and keeps the four fields apart', () => {
    const frame = decodeFrame(pack(3, 2, 123456789012, (f, c) => f * 10 + c));
    expect([frame.nx, frame.ny, frame.steps]).toEqual([3, 2, 123456789012]);
    expect([...frame.ux]).toEqual([0, 1, 2, 3, 4, 5]);
    expect([...frame.uy]).toEqual([10, 11, 12, 13, 14, 15]);
    expect(frame.density[5]).toBe(25);
    expect(frame.vorticity[0]).toBe(30);
  });

  it('refuses anything that is not a whole frame', () => {
    const good = pack(3, 2, 1, () => 0);
    expect(() => decodeFrame(good.slice(0, 20))).toThrow(/shorter/);
    expect(() => decodeFrame(good.slice(0, good.byteLength - 4))).toThrow(/wrong length/);
    const other = good.slice(0);
    new DataView(other).setUint8(0, 66);
    expect(() => decodeFrame(other)).toThrow(/not an AERO frame/);
    const newer = good.slice(0);
    new DataView(newer).setUint32(4, 2, true);
    expect(() => decodeFrame(newer)).toThrow(/version 1/);
  });
});

describe('fields', () => {
  const u = 0.1;
  const n = 20;
  const frame: Frame = {
    nx: 2, ny: 1, steps: 0,
    ux: new Float32Array([0.06, 0]), uy: new Float32Array([0.08, 0]),
    density: new Float32Array([1.015, 1]), vorticity: new Float32Array([0.01, 0]),
  };

  it('are made dimensionless with the inlet velocity and the reference length', () => {
    expect(fieldValue('speed', frame, 0, u, n)).toBeCloseTo(1.0, 6);
    expect(fieldValue('vorticity', frame, 0, u, n)).toBeCloseTo(2.0, 5);
    // Pressure is (density - 1) / 3 and the dynamic pressure is u^2 / 2.
    expect(fieldValue('pressure', frame, 0, u, n)).toBeCloseTo(1.0, 4);
    expect(fieldValue('pressure', frame, 1, u, n)).toBe(0);
  });

  it('map to the ends of the colour ramp outside their range', () => {
    expect(rampIndex(-3, 0, 2)).toBe(0);
    expect(rampIndex(9, 0, 2)).toBe(255);
    expect(rampIndex(1, 0, 2)).toBe(128);
    expect(rampIndex(0, -8, 8)).toBe(128);
  });

  it('put a neutral dark colour at zero of a signed field', () => {
    const mid = [...RAMPS.diverging.slice(128 * 3, 128 * 3 + 3)];
    expect(Math.max(...mid) - Math.min(...mid)).toBeLessThan(12);
    expect(Math.max(...mid)).toBeLessThan(40);
    // Negative is blue, positive is warm.
    expect(RAMPS.diverging[2]!).toBeGreaterThan(RAMPS.diverging[0]!);
    expect(RAMPS.diverging[255 * 3]!).toBeGreaterThan(RAMPS.diverging[255 * 3 + 2]!);
  });

  it('paint the bottom row of the frame at the bottom of the picture', () => {
    const tall: Frame = {
      nx: 1, ny: 2, steps: 0,
      ux: new Float32Array([0, 0.18]), uy: new Float32Array(2),
      density: new Float32Array([1, 1]), vorticity: new Float32Array(2),
    };
    const pixels = new Uint8ClampedArray(8);
    paint(pixels, tall, new Uint8Array([1, 0]), FIELDS.speed, 1, u, n);
    // Picture row 0 is frame row 1 (fast fluid, light); picture row 1 is the solid cell.
    expect([...pixels.slice(0, 3)]).toEqual([...RAMPS.sequential.slice(255 * 3, 255 * 3 + 3)]);
    expect([...pixels.slice(4, 7)]).toEqual(SOLID);
    expect(pixels[3]).toBe(255);
  });
});
