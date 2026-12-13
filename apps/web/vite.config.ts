import adapter from '@sveltejs/adapter-static';
import { sveltekit } from '@sveltejs/kit/vite';
import tailwindcss from '@tailwindcss/vite';
import { readFileSync } from 'node:fs';
import { defineConfig, type Plugin } from 'vite';

const { version } = JSON.parse(readFileSync(new URL('./package.json', import.meta.url), 'utf8')) as { version: string };

// pdf-lib ships the metrics of all 14 standard fonts (about 130 KB gzip of data). The code only embeds the regular
// Helvetica, Times and Courier (engine-pdfium fieldedit.ts) and pdf-lib itself draws check marks and radio dots with
// ZapfDingbats, so the bold, italic and oblique faces of Helvetica and Times are left out to keep the bundle inside
// its budget (NFR-10). Asking pdf-lib for one of them would fail ("buffer error") instead of drawing wrong metrics.
const UNUSED_FONT = /@pdf-lib\/standard-fonts\/es\/(?:Helvetica-(?:Bold|BoldOblique|Oblique)|Times-(?:Bold|BoldItalic|Italic))\.compressed\.json$/;
const leanStandardFonts = (): Plugin => ({
  name: 'folio-lean-standard-fonts',
  enforce: 'pre',
  load: (id) => (UNUSED_FONT.test(id.split('?')[0]!.replaceAll('\\', '/')) ? '""' : null),
});

// One static SPA bundle for both shells (SPEC §8.1): the website and the Tauri webview load the same files.
export default defineConfig({
  plugins: [
    leanStandardFonts(),
    tailwindcss(),
    sveltekit({
      adapter: adapter({ fallback: 'index.html' }),
      // Relative asset paths so the bundle works from any base URL and from tauri://localhost.
      paths: { relative: true },
    }),
  ],
  // The version shown in About comes from package.json, which tools/set-version.ts keeps equal to the tag.
  define: { __APP_VERSION__: JSON.stringify(version) },
  worker: { format: 'es', plugins: () => [leanStandardFonts()] },
  optimizeDeps: { exclude: ['@sqlite.org/sqlite-wasm', '@embedpdf/pdfium'] },
  server: { port: 5173, strictPort: true, fs: { allow: ['../..'] } },
  build: { target: 'es2022', chunkSizeWarningLimit: 900 },
});
