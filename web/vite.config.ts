import react from '@vitejs/plugin-react';
import { defineConfig } from 'vitest/config';

// In development the page comes from Vite and the API from the Python service.
const api = { target: 'http://127.0.0.1:8000', ws: true };

export default defineConfig({
  plugins: [react()],
  server: { host: '127.0.0.1', port: 5173, proxy: { '/api': api } },
  build: { outDir: 'dist', target: 'es2022' },
  test: { environment: 'node', include: ['tests/**/*.test.ts'] },
});
