# Instructions

- Following Playwright test failed.
- Explain why, be concise, respect Playwright best practices.
- Provide a snippet of code with the fix, if possible.

# Test info

- Name: tunnel.spec.ts >> build, run, measure, export, save and compare
- Location: e2e/tunnel.spec.ts:4:1

# Error details

```
Error: locator.check: Clicking the checkbox did not change its state
Call log:
  - waiting for getByRole('row', { name: /cylinder, Re 150/ }).getByRole('checkbox')
    - locator resolved to <input type="checkbox" aria-label="Compare cylinder, Re 150"/>
  - attempting click action
    - waiting for element to be visible, enabled and stable
    - element is visible, enabled and stable
    - scrolling into view if needed
    - done scrolling
    - performing click action
    - click action done
    - waiting for scheduled navigations to finish
    - navigations have finished

```

# Page snapshot

```yaml
- generic [ref=e3]:
  - banner [ref=e4]:
    - heading "AERO flow laboratory" [level=1] [ref=e5]
    - group "Run" [ref=e6]:
      - button "Run" [ref=e7] [cursor=pointer]
      - button "Step 100" [ref=e8] [cursor=pointer]
      - button "Restart" [ref=e9] [cursor=pointer]
    - radiogroup "Field shown" [ref=e10]:
      - radio "Speed" [ref=e11] [cursor=pointer]
      - radio "Vorticity" [checked] [ref=e12] [cursor=pointer]
      - radio "Pressure coefficient" [ref=e13] [cursor=pointer]
    - generic [ref=e14]:
      - generic [ref=e15]: Colour range
      - combobox "Colour range of Vorticity" [ref=e16]:
        - option "half"
        - option "standard" [selected]
        - option "double"
    - generic [ref=e17]:
      - checkbox "Tracers" [checked] [ref=e18]
      - generic [ref=e19]: Tracers
    - group "Export" [ref=e20]:
      - link "CSV" [ref=e22] [cursor=pointer]:
        - /url: api/runs/d55823b79c9c/export?format=csv
      - link "JSON" [ref=e23] [cursor=pointer]:
        - /url: api/runs/d55823b79c9c/export?format=json
      - link "VTK" [ref=e24] [cursor=pointer]:
        - /url: api/runs/d55823b79c9c/export?format=vtk
  - form "Tunnel parameters" [ref=e25]:
    - heading "Body" [level=2] [ref=e26]
    - generic [ref=e27]:
      - generic [ref=e28]: Shape
      - combobox "Shape Reynolds number and coefficients refer to its diameter." [ref=e29]:
        - option "Cylinder" [selected]
        - option "Square"
        - option "Flat plate across the stream"
        - option "NACA four-digit aerofoil"
        - option "Car outline above a moving floor"
      - generic [ref=e30]: Reynolds number and coefficients refer to its diameter.
    - heading "Flow" [level=2] [ref=e31]
    - generic [ref=e32]:
      - generic [ref=e33]: Reynolds number
      - spinbutton "Reynolds number" [ref=e34]: "150"
    - group "Common Reynolds numbers" [ref=e35]:
      - button "20" [ref=e36] [cursor=pointer]
      - button "40" [ref=e37] [cursor=pointer]
      - button "100" [ref=e38] [cursor=pointer]
      - button "150" [pressed] [ref=e39] [cursor=pointer]
      - button "200" [ref=e40] [cursor=pointer]
      - button "400" [ref=e41] [cursor=pointer]
      - button "1000" [ref=e42] [cursor=pointer]
    - generic [ref=e43]:
      - generic [ref=e44]: Initial disturbance
      - combobox "Initial disturbance A small cross-stream bump in the starting field, so a symmetric wake does not wait for rounding errors before it sheds." [ref=e45]:
        - option "none"
        - option "2 % of the inlet velocity" [selected]
        - option "5 % of the inlet velocity"
      - generic [ref=e46]: A small cross-stream bump in the starting field, so a symmetric wake does not wait for rounding errors before it sheds.
    - heading "Grid" [level=2] [ref=e47]
    - generic [ref=e48]:
      - generic [ref=e49]: Cells per length
      - 'combobox "Cells per length More cells: more accurate, slower." [ref=e50]':
        - option "16"
        - option "24" [selected]
        - option "32"
        - option "48"
        - option "64"
      - generic [ref=e51]: "More cells: more accurate, slower."
    - generic [ref=e52]:
      - generic [ref=e53]: Lattice velocity
      - 'combobox "Lattice velocity Lower: less compressibility error, more steps per second of flow." [ref=e54]':
        - option "0.04"
        - option "0.06"
        - option "0.08" [selected]
        - option "0.1"
        - option "0.15"
      - generic [ref=e55]: "Lower: less compressibility error, more steps per second of flow."
    - generic [ref=e56]:
      - generic [ref=e57]:
        - generic [ref=e58]: Tunnel height, L
        - spinbutton "Tunnel height, L" [ref=e59]: "8"
      - generic [ref=e60]:
        - generic [ref=e61]: Behind the body, L
        - spinbutton "Behind the body, L" [ref=e62]: "15"
    - heading "Physical scale" [level=2] [ref=e63]
    - generic [ref=e64]:
      - generic [ref=e65]:
        - generic [ref=e66]: Fluid
        - combobox "Fluid" [ref=e67]:
          - option "air at 20 °C" [selected]
          - option "water at 20 °C"
      - generic [ref=e68]:
        - generic [ref=e69]: Length L, m
        - spinbutton "Length L, m" [ref=e70]: "0.1"
    - button "Build tunnel with these values" [ref=e71] [cursor=pointer]
    - generic [ref=e72]: The view still shows the previous tunnel.
  - main [ref=e73]:
    - region "Tunnel view" [ref=e74]:
      - img "Vorticity computed by the solver, flow from left to right" [ref=e77]
      - generic [ref=e78]:
        - generic [ref=e79]:
          - generic [ref=e80]: "-8.00"
          - generic [ref=e82]: "8.00"
          - generic [ref=e83]: Vorticity in U / L
        - paragraph [ref=e84]: Plane section, computed on 504 x 192 cells. U is the inlet velocity, L the diameter. White streaks are tracers carried by the computed velocity; they are a way to see it, not a result.
  - complementary "Measurements" [ref=e85]:
    - status [ref=e86]: Paused
    - heading "Forces" [level=2] [ref=e87]
    - generic [ref=e88]:
      - generic [ref=e89]:
        - term [ref=e90]: Drag coefficient
        - definition [ref=e91]: "2.15"
      - generic [ref=e92]:
        - term [ref=e93]: Lift coefficient
        - definition [ref=e94]: "0.222"
      - generic "Average from t = 16.2 to 32.3" [ref=e95]:
        - term [ref=e96]: Mean drag
        - definition [ref=e97]: "1.40"
      - generic "Half the peak-to-peak lift in the same window" [ref=e98]:
        - term [ref=e99]: Lift amplitude
        - definition [ref=e100]: "0.491"
      - generic "Given only when at least three lift periods agree within 5 %" [ref=e101]:
        - term [ref=e102]: Strouhal number
        - definition [ref=e103]: not periodic
    - text: Means cover the second half of the run, after the start-up waves.
    - heading "Run" [level=2] [ref=e104]
    - generic [ref=e105]:
      - generic [ref=e106]:
        - term [ref=e107]: Steps
        - definition [ref=e108]: 9,690
      - generic [ref=e109]:
        - term [ref=e110]: Time, L / U
        - definition [ref=e111]: "32.30"
      - generic [ref=e112]:
        - term [ref=e113]: Grid
        - definition [ref=e114]: 504 x 192
      - generic [ref=e115]:
        - term [ref=e116]: Cell updates per second
        - definition [ref=e117]: 11.7 million
      - generic "Relative change of the fluid mass since the start; the inlet and outlet let mass through" [ref=e118]:
        - term [ref=e119]: Mass change
        - definition [ref=e120]: "-5.4e-4"
    - heading "Numerics" [level=2] [ref=e121]
    - generic [ref=e122]:
      - generic [ref=e123]:
        - term [ref=e124]: Reynolds number
        - definition [ref=e125]: "150.0"
      - generic [ref=e126]:
        - term [ref=e127]: Mach number
        - definition [ref=e128]: "0.139"
      - generic "Must stay above 0.5; close to it the run is fragile" [ref=e129]:
        - term [ref=e130]: Relaxation time
        - definition [ref=e131]: "0.5384"
      - generic [ref=e132]:
        - term [ref=e133]: Cell Reynolds number
        - definition [ref=e134]: "6.25"
      - generic [ref=e135]:
        - term [ref=e136]: Blockage
        - definition [ref=e137]: 13 %
      - generic [ref=e138]:
        - term [ref=e139]: Highest speed, U
        - definition [ref=e140]: "1.55"
    - heading "In air at 20 °C" [level=2] [ref=e141]
    - generic [ref=e142]:
      - generic [ref=e143]:
        - term [ref=e144]: Inlet velocity
        - definition [ref=e145]: 22.5 mm/s
      - generic [ref=e146]:
        - term [ref=e147]: Cell
        - definition [ref=e148]: 4.17 mm
      - generic [ref=e149]:
        - term [ref=e150]: Time step
        - definition [ref=e151]: 14.8 ms
      - generic [ref=e152]:
        - term [ref=e153]: Mean drag per metre of span
        - definition [ref=e154]: 42.6 µN
  - region "Force history and saved experiments" [ref=e155]:
    - figure "Drag coefficient" [ref=e156]:
      - img "Drag coefficient over time" [ref=e160]:
        - generic [ref=e161]: "0"
        - generic [ref=e163]: "2.00"
        - generic [ref=e165]: "0"
        - generic [ref=e166]: "10.0"
        - generic [ref=e167]: "20.0"
        - generic [ref=e168]: "30.0"
        - generic [ref=e169]: time in L / U
    - figure "Lift coefficient" [ref=e172]:
      - img "Lift coefficient over time" [ref=e176]:
        - generic [ref=e177]: "-0.500"
        - generic [ref=e179]: "0"
        - generic [ref=e181]: "0"
        - generic [ref=e182]: "10.0"
        - generic [ref=e183]: "20.0"
        - generic [ref=e184]: "30.0"
        - generic [ref=e185]: time in L / U
    - generic [ref=e188]:
      - generic [ref=e189]:
        - generic [ref=e190]:
          - generic [ref=e191]: Save this run as
          - textbox "Save this run as" [ref=e192]:
            - /placeholder: cylinder, Re 150
        - button "Save experiment" [disabled] [ref=e193]
      - table [ref=e194]:
        - rowgroup [ref=e195]:
          - row [ref=e196]:
            - columnheader "Compare" [ref=e197]
            - columnheader "Name" [ref=e198]
            - columnheader "Re" [ref=e199]
            - columnheader "Mean drag" [ref=e200]
            - columnheader "St" [ref=e201]
            - columnheader [ref=e202]
        - rowgroup [ref=e203]:
          - row [ref=e204]:
            - cell [ref=e205]:
              - checkbox "Compare cylinder, Re 150" [active] [ref=e206]
            - cell "cylinder, Re 150" [ref=e207]
            - cell "150.0" [ref=e208]
            - cell "1.41" [ref=e209]
            - cell "n/a" [ref=e210]
            - cell [ref=e211]:
              - button "Delete cylinder, Re 150" [ref=e212] [cursor=pointer]: Delete
```

# Test source

```ts
  1  | import { expect, test } from '@playwright/test';
  2  | 
  3  | // One pass through the laboratory against the real service and the real solver.
  4  | test('build, run, measure, export, save and compare', async ({ page }) => {
  5  |   test.setTimeout(240_000);
  6  |   await page.goto('/');
  7  | 
  8  |   // The default tunnel is built on load and waits.
  9  |   const state = page.getByTestId('state');
  10 |   await expect(state).toHaveText('Paused');
  11 |   const steps = page.locator('.row', { hasText: 'Steps' }).locator('dd');
  12 |   await expect(steps).toHaveText('0');
  13 |   await expect(page.getByText(/Plane section, computed on 504 x 192 cells/)).toBeVisible();
  14 | 
  15 |   // A shape that is not one is refused with the reason, and the tunnel stays.
  16 |   await page.getByLabel('Shape').selectOption('aerofoil');
  17 |   await page.getByLabel('NACA digits').fill('2012');
  18 |   await page.getByRole('button', { name: 'Build tunnel with these values' }).click();
  19 |   await expect(page.getByRole('alert')).toContainText('not a four-digit section');
  20 |   await expect(page.getByText(/computed on 504 x 192 cells/)).toBeVisible();
  21 |   await page.getByLabel('Shape').selectOption('cylinder');
  22 |   await page.getByLabel('Cells per length').selectOption('24');
  23 | 
  24 |   // Run until the wake sheds: the lift has to swing both ways.
  25 |   await page.getByRole('button', { name: 'Run', exact: true }).click();
  26 |   await expect(state).toHaveText('Running');
  27 |   const strouhal = page.locator('.row', { hasText: 'Strouhal number' }).locator('dd');
  28 |   await expect(strouhal).toContainText('periods', { timeout: 200_000 });
  29 |   const value = Number((await strouhal.textContent())!.split(' ')[0]);
  30 |   // A cylinder at Re 150 between moving walls: somewhere near 0.2.
  31 |   expect(value).toBeGreaterThan(0.15);
  32 |   expect(value).toBeLessThan(0.26);
  33 |   const drag = Number(await page.locator('.row', { hasText: 'Mean drag' }).first().locator('dd').textContent());
  34 |   expect(drag).toBeGreaterThan(1.0);
  35 |   expect(drag).toBeLessThan(2.0);
  36 | 
  37 |   // The picture is a field, not a flat colour.
  38 |   const colours = await page.getByTestId('field').evaluate((canvas: HTMLCanvasElement) => {
  39 |     const context = canvas.getContext('2d')!;
  40 |     const data = context.getImageData(0, Math.floor(canvas.height / 2), canvas.width, 1).data;
  41 |     const seen = new Set<number>();
  42 |     for (let i = 0; i < data.length; i += 4) seen.add((data[i]! << 16) | (data[i + 1]! << 8) | data[i + 2]!);
  43 |     return seen.size;
  44 |   });
  45 |   expect(colours).toBeGreaterThan(40);
  46 | 
  47 |   if (process.env.AERO_SCREENSHOT) {
  48 |     await page.mouse.move(700, 20);
  49 |     await page.screenshot({ path: process.env.AERO_SCREENSHOT });
  50 |   }
  51 | 
  52 |   // Pause, then the step count stands still and export is offered.
  53 |   await page.getByRole('button', { name: 'Pause' }).click();
  54 |   await expect(state).toHaveText('Paused');
  55 |   const csv = page.getByRole('link', { name: 'CSV' });
  56 |   await expect(csv).toHaveAttribute('href', /export\?format=csv/);
  57 |   const exported = await page.request.get((await csv.getAttribute('href'))!);
  58 |   expect((await exported.text()).split('\n')[0]).toBe('step,time_in_lengths_per_velocity,drag_coefficient,lift_coefficient');
  59 | 
  60 |   // Save it and lay it over the charts.
  61 |   await page.getByLabel('Save this run as').fill('cylinder, Re 150');
  62 |   await page.getByRole('button', { name: 'Save experiment' }).click();
  63 |   const row = page.getByRole('row', { name: /cylinder, Re 150/ });
  64 |   await expect(row).toBeVisible();
> 65 |   await row.getByRole('checkbox').check();
     |                                   ^ Error: locator.check: Clicking the checkbox did not change its state
  66 |   await expect(page.locator('.chart-legend').first()).toContainText('cylinder, Re 150');
  67 | 
  68 |   await row.getByRole('button', { name: 'Delete cylinder, Re 150' }).click();
  69 |   await expect(row).toHaveCount(0);
  70 | });
  71 | 
```