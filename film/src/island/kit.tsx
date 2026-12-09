import React from 'react';
import { AbsoluteFill, interpolate, staticFile, useCurrentFrame, useVideoConfig, delayRender, continueRender } from 'remotion';
import { theme } from '../theme';
import { clamp, easeOut, usePop } from '../components/motion';

// The dashboard's room: cool light from the top right, deep navy below.
export const Room: React.FC = () => (
  <AbsoluteFill
    style={{
      background: `radial-gradient(1400px 900px at 78% -8%, ${theme.roomA} 0%, transparent 60%), radial-gradient(1200px 1000px at 8% 100%, ${theme.roomB} 0%, transparent 65%), linear-gradient(160deg, ${theme.roomC}, ${theme.roomD})`,
    }}
  />
);

export const Glass: React.FC<{ style?: React.CSSProperties; children?: React.ReactNode; strong?: boolean }> = ({ style, children, strong }) => (
  <div
    style={{
      background: strong ? theme.glass : theme.card,
      border: `1px solid ${theme.line}`,
      borderRadius: 36,
      boxShadow: strong ? '0 40px 100px rgba(0,0,0,.45)' : undefined,
      backdropFilter: 'blur(26px)',
      ...style,
    }}
  >
    {children}
  </div>
);

/** Fades and lifts its children in at frame `at`. */
export const Rise: React.FC<{ at: number; children: React.ReactNode; style?: React.CSSProperties; y?: number }> = ({ at, children, style, y = 26 }) => {
  const p = usePop(at, 18);
  return <div style={{ opacity: Math.min(1, p), transform: `translateY(${String((1 - p) * y)}px)`, ...style }}>{children}</div>;
};

export const Label: React.FC<{ children: React.ReactNode; color?: string; size?: number }> = ({ children, color = theme.ink3, size = 26 }) => (
  <div style={{ font: `500 ${String(size)}px ${theme.font}`, color, letterSpacing: '.01em' }}>{children}</div>
);

export const Big: React.FC<{ children: React.ReactNode; size?: number; color?: string; style?: React.CSSProperties }> = ({ children, size = 120, color = theme.ink, style }) => (
  <div style={{ font: `600 ${String(size)}px/1.02 ${theme.font}`, letterSpacing: '-.02em', color, ...style }}>{children}</div>
);

export const Chip: React.FC<{ children: React.ReactNode; on?: boolean }> = ({ children, on }) => (
  <div
    style={{
      display: 'inline-flex', alignItems: 'center', gap: 12, padding: '14px 26px', borderRadius: 999,
      background: on ? theme.lime : theme.card2, color: on ? theme.onAccent : theme.ink, font: `500 28px ${theme.font}`,
    }}
  >
    {children}
  </div>
);

/** Reads a text file from public/ once (the real run outputs). */
export function useLines(file: string): string[] {
  const [lines, setLines] = React.useState<string[]>([]);
  const [handle] = React.useState(() => delayRender(`Loading ${file}`));
  React.useEffect(() => {
    fetch(staticFile(file))
      .then((r) => r.text())
      .then((t) => { setLines(t.replace(/\r/g, '').split('\n').filter((l) => l.trim() !== '')); })
      .catch((e: unknown) => { console.error(e); })
      .finally(() => { continueRender(handle); });
  }, [file, handle]);
  return lines;
}

/**
 * A terminal window of real output. Lines appear from `at` at `perFrame` lines a frame; the window keeps the last
 * `rows` lines in view. `mark` colours lines that match.
 */
export const Terminal: React.FC<{
  title: string;
  lines: string[];
  at?: number;
  perFrame?: number;
  rows?: number;
  width: number;
  size?: number;
  mark?: (l: string) => string | undefined;
  wrap?: boolean;
}> = ({ title, lines, at = 0, perFrame = 1, rows = 14, width, size = 22, mark, wrap }) => {
  const frame = useCurrentFrame();
  const shown = Math.max(0, Math.min(lines.length, Math.floor((frame - at) * perFrame)));
  const view = lines.slice(Math.max(0, shown - rows), shown);
  return (
    <div style={{ width, borderRadius: 28, background: theme.term, border: `1px solid ${theme.line}`, overflow: 'hidden', boxShadow: '0 30px 80px rgba(30,20,14,.4)' }}>
      <div style={{ display: 'flex', alignItems: 'center', gap: 10, padding: '16px 22px', borderBottom: `1px solid ${theme.line}` }}>
        {['#ff8a7a', '#ffd166', theme.lime].map((c) => <div key={c} style={{ width: 13, height: 13, borderRadius: 7, background: c, opacity: 0.85 }} />)}
        <div style={{ marginLeft: 12, font: `500 20px ${theme.font}`, color: theme.ink3 }}>{title}</div>
      </div>
      <div style={{ padding: '18px 24px', height: rows * size * 1.5 + 36, boxSizing: 'border-box', overflow: 'hidden' }}>
        {view.map((l, i) => (
          <div
            key={`${String(shown)}-${String(i)}`}
            style={{
              font: `400 ${String(size)}px/1.5 ${theme.mono}`, color: mark?.(l) ?? theme.ink2,
              whiteSpace: wrap ? 'pre-wrap' : 'pre', overflow: 'hidden', textOverflow: 'ellipsis', wordBreak: 'break-all',
            }}
          >
            {l}
          </div>
        ))}
      </div>
    </div>
  );
};

/** A lime ring gauge like the dashboard's, filled to value/total. */
export const Ring: React.FC<{ value: number; total: number; size: number; color?: string; children?: React.ReactNode }> = ({ value, total, size, color = theme.lime, children }) => {
  const r = size / 2 - 18;
  const c = 2 * Math.PI * r;
  const arc = 0.8;
  return (
    <div style={{ position: 'relative', width: size, height: size }}>
      <svg width={size} height={size} style={{ transform: 'rotate(126deg)' }}>
        <circle cx={size / 2} cy={size / 2} r={r} fill="none" stroke="rgba(255,255,255,.16)" strokeWidth={22} strokeLinecap="round" strokeDasharray={`${String(c * arc)} ${String(c)}`} />
        <circle cx={size / 2} cy={size / 2} r={r} fill="none" stroke={color} strokeWidth={22} strokeLinecap="round" strokeDasharray={`${String(c * arc * Math.max(0.001, value / total))} ${String(c)}`} />
      </svg>
      <div style={{ position: 'absolute', inset: 0, display: 'grid', placeItems: 'center', textAlign: 'center' }}>{children}</div>
    </div>
  );
};

/** Horizontal bar that grows to `frac` from `at`. */
export const Bar: React.FC<{ frac: number; at: number; color: string; height?: number; width: number }> = ({ frac, at, color, height = 64, width }) => {
  const frame = useCurrentFrame();
  const { fps } = useVideoConfig();
  const t = interpolate(frame, [at, at + fps * 1.1], [0, 1], { ...clamp, easing: easeOut });
  return (
    <div style={{ width, height, borderRadius: height / 2, background: 'rgba(255,255,255,.1)' }}>
      <div style={{ width: Math.max(height, width * frac * t), height, borderRadius: height / 2, background: color }} />
    </div>
  );
};

export const fmt = (n: number) => Math.round(n).toLocaleString('en-US');

/** The figures the dashboard shows, from public/data.json (written from dashboard/data.js by scripts/sync-data.mjs). */
export type Run = { ticks: number; misses: number; worst_us: number; requests: number; restarts: number; trace: [number, number, number][]; each?: { runner: string; misses: number; worst_us: number }[] };
export type Sys = { runs: Record<string, Run>; kernel_trace?: { ready_to_running_us: { p50: number; p99: number; max: number } } };
export type IslandData = { label: string; scenarios: { id: string; name: string }[]; systems: Record<string, Sys> };
export function useData(): IslandData | null {
  const [data, setData] = React.useState<IslandData | null>(null);
  const [handle] = React.useState(() => delayRender('Loading data.json'));
  React.useEffect(() => {
    fetch(staticFile('data.json'))
      .then((r) => r.json() as Promise<IslandData>)
      .then(setData)
      .catch((e: unknown) => { console.error(e); })
      .finally(() => { continueRender(handle); });
  }, [handle]);
  return data;
}
