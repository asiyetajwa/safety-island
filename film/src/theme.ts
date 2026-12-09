import { continueRender, delayRender, staticFile } from 'remotion';

// Safety Island's look, the results dashboard's own tokens: deep navy glass, cool light from the top right, white
// ink, one blue accent; green where the deadline held, red where it did not. Poppins and JetBrains Mono (SIL OFL).
export const theme = {
  roomA: '#1a2a4a',
  roomB: '#070a12',
  roomC: '#111827',
  roomD: '#0b0f17',
  glass: 'rgba(22, 28, 40, 0.72)',
  card: 'rgba(22, 30, 46, 0.62)',
  card2: 'rgba(120, 150, 200, 0.14)',
  line: 'rgba(120, 150, 200, 0.18)',
  ink: '#e6ecf5',
  ink2: 'rgba(230, 236, 245, 0.74)',
  ink3: '#8a97ad',
  lime: '#3d8bff',
  onAccent: '#ffffff',
  ok: '#4ad295',
  red: '#ff6b6b',
  term: 'rgba(6, 9, 16, 0.78)',
  font: "'Poppins', system-ui, sans-serif",
  mono: "'JetBrains Mono', ui-monospace, monospace",
  tile: '#111827',
} as const;

let fontsRequested = false;

export function ensureFonts(): void {
  if (fontsRequested || typeof document === 'undefined') return;
  fontsRequested = true;
  const handle = delayRender('Loading fonts');
  const faces = [
    ...[400, 500, 600].map((w) => new FontFace('Poppins', `url(${staticFile(`fonts/poppins-${String(w)}.woff2`)}) format('woff2')`, { weight: String(w) })),
    ...[400, 500].map((w) => new FontFace('JetBrains Mono', `url(${staticFile(`fonts/mono-${String(w)}.woff2`)}) format('woff2')`, { weight: String(w) })),
  ];
  Promise.all(faces.map((f) => f.load().then((x) => { document.fonts.add(x); })))
    .catch((err: unknown) => { console.error(err); })
    .finally(() => { continueRender(handle); });
}
