/** Numbers as an engineer reads them: a fixed count of significant digits, no noise. */
export function num(value: number | null | undefined, digits = 3): string {
  if (value === null || value === undefined || !Number.isFinite(value)) return 'n/a';
  if (value === 0) return '0';
  const magnitude = Math.abs(value);
  if (magnitude >= 1e5 || magnitude < 1e-3) return value.toExponential(Math.max(0, digits - 1)).replace('e+', 'e');
  const decimals = Math.max(0, digits - 1 - Math.floor(Math.log10(magnitude)));
  return value.toFixed(decimals);
}

export function count(value: number): string {
  return Math.round(value).toLocaleString('en-US');
}

/** A value with an SI prefix, for the physical read-outs. */
export function si(value: number, unit: string): string {
  if (!Number.isFinite(value)) return 'n/a';
  const prefixes: [number, string][] = [[1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n']];
  const magnitude = Math.abs(value);
  for (const [factor, prefix] of prefixes) {
    if (magnitude >= factor) return `${num(value / factor)} ${prefix}${unit}`;
  }
  return `${num(value / 1e-9)} n${unit}`;
}

/** Lower and upper bound that show a signal without its start-up spikes. */
export function robustRange(time: number[], values: number[]): [number, number] {
  if (values.length === 0) return [0, 1];
  const last = time[time.length - 1] ?? 0;
  const kept = values.filter((_, i) => (time[i] ?? 0) >= 0.25 * last).sort((a, b) => a - b);
  const sorted = kept.length >= 8 ? kept : [...values].sort((a, b) => a - b);
  const at = (q: number) => sorted[Math.min(sorted.length - 1, Math.floor(q * sorted.length))]!;
  let low = at(0.02);
  let high = at(0.98);
  if (high - low < 1e-6) { low -= 0.5; high += 0.5; }
  const pad = 0.15 * (high - low);
  return [low - pad, high + pad];
}
