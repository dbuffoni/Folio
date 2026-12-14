import adapter from '@sveltejs/adapter-static';
import { sveltekit } from '@sveltejs/kit/vite';
import tailwindcss from '@tailwindcss/vite';
import { readFileSync } from 'node:fs';
import { defineConfig, type Plugin } from 'vite';

const { version } = JSON.parse(readFileSync(new URL('./package.json', import.meta.url), 'utf8')) as { version: string };

// pdf-lib ships the metrics of all 14 standard fonts. Folio embeds only Helvetica, Helvetica Bold, Times Roman and
// Courier (and pdf-lib itself draws check marks with ZapfDingbats), so the metrics of the others are replaced by an
// empty module: it keeps the JavaScript under the bundle budget (NFR-10) and nothing can load them by accident.
const UNUSED_STANDARD_FONTS = /standard-fonts[\\/].*[\\/](Helvetica-Oblique|Helvetica-BoldOblique|Times-Bold|Times-Italic|Times-BoldItalic|Courier-Bold|Courier-Oblique|Courier-BoldOblique|Symbol)\.compressed\.json/;
const stubUnusedFonts = (): Plugin => ({
  name: 'folio-stub-unused-standard-fonts',
  enforce: 'pre',
  load: (id) =>  (UNUSED_STANDARD_FONTS.test(id) ? '""' : null),
});

// One static SPA bundle for both shells (SPEC §8.1): the website and the Tauri webview load the same files.
export default defineConfig({
  plugins: [
    stubUnusedFonts(),
    tailwindcss(),
    sveltekit({
      adapter: adapter({ fallback: 'index.html' }),
      // Relative asset paths so the bundle works from any base URL and from tauri://localhost.
      paths: { relative: true },
    }),
  ],
  // The version shown in About comes from package.json, which tools/set-version.ts keeps equal to the tag.
  define: { __APP_VERSION__: JSON.stringify(version) },
  worker: { format: 'es', plugins: () => [stubUnusedFonts()] },
  optimizeDeps: { exclude: ['@sqlite.org/sqlite-wasm', '@embedpdf/pdfium'] },
  server: { port: 5173, strictPort: true, fs: { allow: ['../..'] } },
  build: { target: 'es2022', chunkSizeWarningLimit: 900 },
});
