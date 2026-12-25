import { expect, test } from '@playwright/test';

// One pass through the laboratory against the real service and the real solver.
test('build, run, measure, export, save and compare', async ({ page }) => {
  test.setTimeout(420_000);
  await page.goto('/');

  // The default tunnel is built on load and waits.
  const state = page.getByTestId('state');
  await expect(state).toHaveText('Paused');
  const steps = page.locator('.row', { hasText: 'Steps' }).locator('dd');
  await expect(steps).toHaveText('0');
  await expect(page.getByText(/Plane section, computed on 504 x 192 cells/)).toBeVisible();

  // Run until the wake sheds: the lift has to swing both ways.
  await page.getByRole('button', { name: 'Run', exact: true }).click();
  await expect(state).toHaveText('Running');
  // It starts from rest; the inlet speeds up and the note about it goes away.
  await expect(page.getByTestId('ramp')).toContainText('Inlet at');
  await expect(page.getByTestId('ramp')).toHaveCount(0, { timeout: 120_000 });
  const strouhal = page.locator('.row', { hasText: 'Strouhal number' }).locator('dd');
  await expect(strouhal).toContainText('periods', { timeout: 300_000 });
  const value = Number((await strouhal.textContent())!.split(' ')[0]);
  // A cylinder at Re 150 between moving walls: somewhere near 0.2.
  expect(value).toBeGreaterThan(0.15);
  expect(value).toBeLessThan(0.26);
  const drag = Number(await page.locator('.row', { hasText: 'Mean drag' }).first().locator('dd').textContent());
  expect(drag).toBeGreaterThan(1.0);
  expect(drag).toBeLessThan(2.0);

  // The picture is a field, not a flat colour.
  const colours = await page.getByTestId('field').evaluate((canvas: HTMLCanvasElement) => {
    const context = canvas.getContext('2d')!;
    const data = context.getImageData(0, Math.floor(canvas.height / 2), canvas.width, 1).data;
    const seen = new Set<number>();
    for (let i = 0; i < data.length; i += 4) seen.add((data[i]! << 16) | (data[i + 1]! << 8) | data[i + 2]!);
    return seen.size;
  });
  expect(colours).toBeGreaterThan(40);

  if (process.env.AERO_SCREENSHOT) {
    await page.mouse.move(700, 20);
    await page.screenshot({ path: process.env.AERO_SCREENSHOT });
  }

  // Pause, then the step count stands still and export is offered.
  await page.getByRole('button', { name: 'Pause' }).click();
  await expect(state).toHaveText('Paused');
  const csv = page.getByRole('link', { name: 'CSV' });
  await expect(csv).toHaveAttribute('href', /export\?format=csv/);
  const exported = await page.request.get((await csv.getAttribute('href'))!);
  expect((await exported.text()).split('\n')[0]).toBe('step,time_in_lengths_per_velocity,drag_coefficient,lift_coefficient');

  // Save it and lay it over the charts.
  await page.getByLabel('Save this run as').fill('cylinder, Re 150');
  await page.getByRole('button', { name: 'Save experiment' }).click();
  const row = page.getByRole('row', { name: /cylinder, Re 150/ });
  await expect(row).toBeVisible();
  await row.getByRole('checkbox').click();
  await expect(row.getByRole('checkbox')).toBeChecked();
  await expect(page.locator('.chart-legend').first()).toContainText('cylinder, Re 150');

  await row.getByRole('button', { name: 'Delete cylinder, Re 150' }).click();
  await expect(row).toHaveCount(0);

  // A shape that is not one is refused with the reason, and the tunnel stays.
  await page.getByLabel('Shape').selectOption('aerofoil');
  await page.getByLabel('NACA digits').fill('2012');
  await page.getByRole('button', { name: 'Build tunnel with these values' }).click();
  await expect(page.getByRole('alert')).toContainText('not a four-digit section');
  await expect(page.getByText(/computed on 504 x 192 cells/)).toBeVisible();
  await page.getByLabel('Shape').selectOption('cylinder');
});
