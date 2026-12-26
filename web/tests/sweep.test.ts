import { describe, expect, it } from 'vitest';
import { fullRange, nearest, ticks } from '../src/Chart';
import { parseValues } from '../src/Sweeps';

describe('parseValues', () => {
  it('reads numbers separated by commas, spaces or semicolons', () => {
    expect(parseValues('60, 80 100;150')).toEqual([60, 80, 100, 150]);
    expect(parseValues(' -4,0,  4.5 ')).toEqual([-4, 0, 4.5]);
    expect(parseValues('1e3')).toEqual([1000]);
  });
  it('refuses the whole list if one entry is not a number', () => {
    expect(parseValues('60, eighty, 100')).toBeNull();
    expect(parseValues('')).toBeNull();
    expect(parseValues('1,,2')).toEqual([1, 2]);
  });
});

describe('charts of a few points', () => {
  it('keep every point inside the frame, also on a negative axis', () => {
    const [low, high] = fullRange([-4, 0, 8]);
    expect(low).toBeLessThan(-4);
    expect(high).toBeGreaterThan(8);
    expect(high - low).toBeLessThan(16);
    // Ticks are round numbers inside that frame.
    expect(ticks(low, high, 6)).toEqual([-5, 0, 5]);
  });
  it('give a single value or equal values some room', () => {
    const [low, high] = fullRange([1.5, 1.5]);
    expect(low).toBeLessThan(1.5);
    expect(high).toBeGreaterThan(1.5);
    expect(fullRange([])).toEqual([0, 1]);
  });
  it('snap the read-out to the closest measured point', () => {
    expect(nearest([60, 80, 100, 150, 200], 88)).toBe(1);
    expect(nearest([60, 80, 100, 150, 200], 91)).toBe(2);
    expect(nearest([60, 80, 100, 150, 200], 5000)).toBe(4);
  });
});
