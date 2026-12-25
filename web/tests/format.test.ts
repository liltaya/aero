import { describe, expect, it } from 'vitest';
import { ticks, valueAt } from '../src/Chart';
import { count, num, robustRange, si } from '../src/format';

describe('num', () => {
  it('keeps three significant digits', () => {
    expect(num(1.33624)).toBe('1.34');
    expect(num(0.019812)).toBe('0.0198');
    expect(num(152.4)).toBe('152');
    expect(num(150, 4)).toBe('150.0');
    expect(num(-0.5384, 4)).toBe('-0.5384');
    expect(num(0)).toBe('0');
  });
  it('switches to powers of ten for very small and very large values', () => {
    expect(num(-0.00081979, 2)).toBe('-8.2e-4');
    expect(num(5.586e7)).toBe('5.59e7');
  });
  it('says so when there is no value', () => {
    expect(num(null)).toBe('n/a');
    expect(num(Number.NaN)).toBe('n/a');
  });
});

describe('si and count', () => {
  it('pick a prefix', () => {
    expect(si(0.0225, 'm/s')).toBe('22.5 mm/s');
    expect(si(0.00417, 'm')).toBe('4.17 mm');
    expect(si(1.48e-5, 's')).toBe('14.8 µs');
    expect(si(3.2, 'N')).toBe('3.20 N');
  });
  it('group thousands', () => expect(count(1234567.4)).toBe('1,234,567'));
});

describe('robustRange', () => {
  it('ignores the start-up spike of a force signal', () => {
    const time = Array.from({ length: 400 }, (_, i) => i * 0.1);
    const values = time.map((t, i) => (i < 20 ? -40 + 4 * i : 1.3 + 0.1 * Math.sin(t)));
    const [low, high] = robustRange(time, values);
    expect(low).toBeGreaterThan(1.0);
    expect(high).toBeLessThan(1.6);
    expect(low).toBeLessThan(1.2);
    expect(high).toBeGreaterThan(1.4);
  });
  it('gives a constant signal some room', () => {
    const [low, high] = robustRange([0, 1, 2], [2, 2, 2]);
    expect(high - low).toBeGreaterThan(1);
  });
  it('has an answer for no data', () => expect(robustRange([], [])).toEqual([0, 1]));
});

describe('chart helpers', () => {
  it('place round ticks inside the range', () => {
    expect(ticks(0, 10, 5)).toEqual([0, 2, 4, 6, 8, 10]);
    expect(ticks(-0.12, 0.13, 3)).toEqual([-0.1, 0, 0.1]);
    expect(ticks(1.21, 1.47, 3).every((t) => t >= 1.21 && t <= 1.47)).toBe(true);
  });
  it('read a series at a time, and nothing outside it', () => {
    const series = { name: 'a', colour: '#fff', x: [0, 1, 2, 3], y: [10, 11, 12, 13] };
    expect(valueAt(series, 1.6)).toBe(11);
    expect(valueAt(series, 3)).toBe(13);
    expect(valueAt(series, 3.5)).toBeNull();
    expect(valueAt(series, -1)).toBeNull();
  });
});
