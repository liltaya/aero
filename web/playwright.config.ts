import { defineConfig } from '@playwright/test';

// Starts its own service on a separate port with a throwaway database.
const port = 8138;

export default defineConfig({
  testDir: 'e2e',
  timeout: 120_000,
  workers: 1,
  use: {
    baseURL: `http://127.0.0.1:${port}`,
    viewport: { width: 1440, height: 900 },
    launchOptions: { executablePath: process.env.CHROMIUM_PATH || undefined },
  },
  webServer: {
    command: `python -m aero.service --port ${port}`,
    url: `http://127.0.0.1:${port}/api/options`,
    env: { AERO_DATABASE: 'test-results/e2e.sqlite' },
    timeout: 60_000,
  },
});
