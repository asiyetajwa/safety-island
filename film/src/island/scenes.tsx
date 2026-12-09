import React from 'react';
import { AbsoluteFill, interpolate, useCurrentFrame } from 'remotion';
import { theme } from '../theme';
import { BlurText, clamp, easeOut } from '../components/motion';
import { Bar, Big, Chip, Glass, Label, Rise, Terminal, fmt, useData, useLines } from './kit';
import type { IslandData, Run } from './kit';
import type { SceneId } from './script';

// Every figure on screen comes from public/data.json (dashboard/data.js, written by harness/collect.py: the median of
// the runners); every terminal shows real files from the run or the source (public/real, scripts/sync-real.mjs).

type P = { duration: number };
const QNX = 'QNX 8.0';
const FIFO = 'Linux (fifo)';
const DEADLINE = 'Linux (deadline)';
const OTHER = 'Linux (other)';

const Center: React.FC<{ children: React.ReactNode; style?: React.CSSProperties }> = ({ children, style }) => (
  <AbsoluteFill style={{ display: 'flex', alignItems: 'center', justifyContent: 'center', ...style }}>{children}</AbsoluteFill>
);
const Stage: React.FC<{ children: React.ReactNode }> = ({ children }) => (
  <AbsoluteFill style={{ padding: '90px 140px', boxSizing: 'border-box', fontFamily: theme.font, color: theme.ink, display: 'flex', flexDirection: 'column', justifyContent: 'center' }}><div>{children}</div></AbsoluteFill>
);
const Kicker: React.FC<{ children: React.ReactNode; at?: number }> = ({ children, at = 0 }) => (
  <Rise at={at}><Label color={theme.lime} size={30}>{children}</Label></Rise>
);
const Body: React.FC<{ children: React.ReactNode; style?: React.CSSProperties }> = ({ children, style }) => (
  <div style={{ font: `400 32px/1.45 ${theme.font}`, color: theme.ink2, ...style }}>{children}</div>
);

const run = (d: IslandData | null, sys: string, sc: string): Run | undefined => d?.systems[sys]?.runs[sc];
const faultIds = (d: IslandData | null) => (d?.scenarios ?? []).filter((s) => s.id !== 'idle');


/** A strip of 1 ms ticks: green until `failFrom` (a frame), then some ticks turn red as the rich side takes the CPU. */
const TickStrip: React.FC<{ at: number; failFrom?: number; width: number; n?: number }> = ({ at, failFrom, width, n = 48 }) => {
  const frame = useCurrentFrame();
  const gap = 8;
  const w = (width - gap * (n - 1)) / n;
  return (
    <div style={{ display: 'flex', gap }}>
      {Array.from({ length: n }, (_, i) => {
        const on = frame >= at + i * 0.8;
        const bad = failFrom !== undefined && frame >= failFrom + (i - n / 2) * 0.8 && i >= n / 2 && i % 3 !== 0;
        return <div key={i} style={{ width: w, height: 90, borderRadius: 10, background: bad ? theme.red : theme.ok, opacity: on ? (bad ? 0.95 : 0.85) : 0.08 }} />;
      })}
    </div>
  );
};

// 1. Our worry
const Hook: React.FC<P> = () => (
  <Stage>
    <Kicker>What kept worrying us</Kicker>
    <Rise at={6}><Big size={104} style={{ marginTop: 26, maxWidth: 1400 }}>Safety critical code and ordinary code, on one processor</Big></Rise>
    <Rise at={30}><div style={{ marginTop: 70 }}><TickStrip at={36} width={1640} /></div></Rise>
    <Rise at={40}><Label size={26} color={theme.ink3}>A loop that must finish every millisecond</Label></Rise>
  </Stage>
);

// 2. The two sides
const Two: React.FC<P> = () => (
  <Stage>
    <div style={{ display: 'flex', gap: 48 }}>
      <Rise at={4}>
        <Glass strong style={{ width: 780, padding: 60, boxSizing: 'border-box', border: `2px solid ${theme.ok}` }}>
          <Label color={theme.ok}>The safety side</Label>
          <Big size={84} style={{ marginTop: 20 }}>Must never be late</Big>
          <Body style={{ marginTop: 28 }}>One tick every millisecond. Each tick finishes before the next.</Body>
        </Glass>
      </Rise>
      <Rise at={40}>
        <Glass strong style={{ width: 780, padding: 60, boxSizing: 'border-box' }}>
          <Label color={theme.red}>The rich side</Label>
          <Big size={84} style={{ marginTop: 20 }}>Ordinary code</Big>
          <div style={{ display: 'flex', gap: 16, marginTop: 34, flexWrap: 'wrap' }}>
            {['Hangs', 'Crashes', 'Eats the CPU'].map((t, i) => <Rise key={t} at={70 + i * 14}><Chip>{t}</Chip></Rise>)}
          </div>
        </Glass>
      </Rise>
    </div>
  </Stage>
);

// 3. The trap: real-time priority for the interface
const Priority: React.FC<P> = ({ duration }) => (
  <Stage>
    <Kicker>The trap</Kicker>
    <Rise at={6}><Big size={92} style={{ marginTop: 26, maxWidth: 1500 }}>Give the interface real time priority, and one bug steals the processor</Big></Rise>
    <Rise at={30}><div style={{ marginTop: 80 }}><TickStrip at={30} failFrom={Math.round(duration * 0.45)} width={1640} /></div></Rise>
    <Rise at={Math.round(duration * 0.45)}><Label size={26} color={theme.red}>Ticks finish late</Label></Rise>
  </Stage>
);

// 4. Title
const Title: React.FC<P> = () => (
  <Center style={{ flexDirection: 'column' }}>
    <BlurText text="Safety Island" at={4} style={{ font: `600 190px ${theme.font}`, color: theme.ink, letterSpacing: '-.03em' }} />
    <Rise at={34}><div style={{ marginTop: 34 }}><Chip on>On QNX 8.0</Chip></div></Rise>
  </Center>
);

// 5. The loop: a timer pulse on its own channel; a resource manager is its only door
const Loop: React.FC<P> = () => {
  const code = useLines('real/safety.c');
  const log = useLines('real/safety.log');
  const mark = (l: string) => (/ChannelCreate|SIGEV_PULSE|timer_create|MsgReceivePulse/.test(l) ? theme.lime : undefined);
  return (
    <Stage>
      <div style={{ display: 'flex', gap: 56, alignItems: 'center' }}>
        <div style={{ width: 560 }}>
          <Kicker>The safety loop</Kicker>
          <Rise at={6}><Big size={80} style={{ marginTop: 22 }}>1,000 ticks a second</Big></Rise>
          <Rise at={20}><Body style={{ marginTop: 26 }}>A timer pulse on its own channel wakes it. Its only door is a resource manager, reached by message.</Body></Rise>
          <Rise at={44}><div style={{ marginTop: 34, display: 'flex', gap: 14, flexWrap: 'wrap' }}><Chip>MsgReceivePulse</Chip><Chip>resmgr_attach</Chip></div></Rise>
        </div>
        <Rise at={10}>
          <div style={{ display: 'flex', flexDirection: 'column', gap: 24 }}>
            <Terminal title="src/safety.c" lines={code} at={12} perFrame={1.2} rows={15} width={1040} size={19} mark={mark} />
            <Terminal title="island-safety on QNX 8.0" lines={log} at={60} perFrame={0.1} rows={2} width={1040} size={20} />
          </div>
        </Rise>
      </div>
    </Stage>
  );
};

// 6. The budget: SCHED_SPORADIC, 2 ms in every 10 at priority 50, then priority 10
const Budget: React.FC<P> = () => {
  const frame = useCurrentFrame();
  const code = useLines('real/budget.c');
  const W = 1640;
  const periods = 3;
  const pw = W / periods;
  const t = interpolate(frame, [30, 120], [0, 1], { ...clamp, easing: easeOut });
  return (
    <Stage>
      <Kicker>The rich side's budget</Kicker>
      <Rise at={6}><Big size={84} style={{ marginTop: 22 }}>Real time priority, inside a budget</Big></Rise>
      <Rise at={20}>
        <div style={{ position: 'relative', width: W, height: 220, marginTop: 56 }}>
          {Array.from({ length: periods }, (_, i) => (
            <React.Fragment key={i}>
              <div style={{ position: 'absolute', left: i * pw, top: 0, width: pw * 0.2 * Math.min(1, t * periods - i < 0 ? 0 : 1) - 6, height: 110, borderRadius: 14, background: theme.lime, opacity: t * periods > i ? 1 : 0 }} />
              <div style={{ position: 'absolute', left: i * pw + pw * 0.2, top: 130, width: pw * 0.8 - 6, height: 70, borderRadius: 14, background: theme.card2, opacity: t * periods > i + 0.2 ? 1 : 0 }} />
              <div style={{ position: 'absolute', left: i * pw, top: 206, font: `500 22px ${theme.mono}`, color: theme.ink3 }}>{`${String(i * 10)} ms`}</div>
            </React.Fragment>
          ))}
        </div>
      </Rise>
      <div style={{ display: 'flex', gap: 40, marginTop: 40, alignItems: 'flex-start' }}>
        <Rise at={50}><div style={{ width: 600 }}><Label color={theme.lime}>Priority 50 for 2 ms in every 10</Label><Label>Then priority 10, far below the safety loop's 60</Label></div></Rise>
        <Rise at={70}><Terminal title="src/budget.c" lines={code.slice(-6)} at={72} perFrame={0.5} rows={6} width={1000} size={18} mark={(l) => (l.includes('SCHED_SPORADIC') ? theme.lime : undefined)} /></Rise>
      </div>
    </Stage>
  );
};

// 7. Supervision: QPLMS, with its real configuration and slog2 log
const Supervise: React.FC<P> = () => {
  const cfg = useLines('real/plms.cfg');
  const log = useLines('real/slog2.txt');
  return (
    <Stage>
      <Kicker>Watched by QNX's launch and monitoring service</Kicker>
      <Rise at={6}><Big size={80} style={{ marginTop: 22 }}>Heartbeat missed, restarted</Big></Rise>
      <div style={{ display: 'flex', gap: 32, marginTop: 50 }}>
        <Rise at={14}><Terminal title="QPLMS component" lines={cfg} at={16} perFrame={0.6} rows={11} width={760} size={18} mark={(l) => (/monitor|RESTART/.test(l) ? theme.lime : undefined)} /></Rise>
        <Rise at={30}><Terminal title="slog2info" lines={log} at={40} perFrame={0.35} rows={11} width={880} size={18} mark={(l) => (l.includes('FAIL_HB') ? theme.red : l.includes('Starting') ? theme.ok : undefined)} /></Rise>
      </div>
    </Stage>
  );
};

// 8. The attacks
const Attack: React.FC<P> = () => {
  const d = useData();
  return (
    <Stage>
      <Kicker>Then we attacked it</Kicker>
      <Rise at={6}><Big size={92} style={{ marginTop: 22 }}>Six scenarios, 30 seconds each</Big></Rise>
      <div style={{ display: 'grid', gridTemplateColumns: 'repeat(3, 1fr)', gap: 28, marginTop: 60, width: 1640 }}>
        {(d?.scenarios ?? []).map((s, i) => (
          <Rise key={s.id} at={20 + i * 10}>
            <Glass style={{ padding: '38px 40px' }}>
              <Label size={22}>{s.id === 'idle' ? 'Baseline' : 'Fault'}</Label>
              <div style={{ font: `600 44px/1.15 ${theme.font}`, marginTop: 12 }}>{s.name}</div>
            </Glass>
          </Rise>
        ))}
      </div>
      <Rise at={90}><Label size={26}>Every tick timed, on three cloud runners</Label></Rise>
    </Stage>
  );
};

// 9. QNX held: every runner, every scenario, zero
const Held: React.FC<P> = () => {
  const d = useData();
  const sc = d?.scenarios ?? [];
  const runners = ['runner-1', 'runner-2', 'runner-3'];
  return (
    <Stage>
      <div style={{ display: 'flex', gap: 80, alignItems: 'center' }}>
        <div style={{ width: 520 }}>
          <Kicker>QNX 8.0</Kicker>
          <Rise at={6}><Big size={260} color={theme.ok} style={{ marginTop: 10 }}>0</Big></Rise>
          <Rise at={16}><Body>missed ticks in every run</Body></Rise>
        </div>
        <div>
          <div style={{ display: 'grid', gridTemplateColumns: `300px repeat(${String(runners.length)}, 200px)`, gap: 16, alignItems: 'center' }}>
            <div />
            {runners.map((r) => <Label key={r} size={22}>{r.replace('runner-', 'Runner ')}</Label>)}
            {sc.map((s, i) => (
              <React.Fragment key={s.id}>
                <Rise at={10 + i * 6}><div style={{ font: `500 26px ${theme.font}` }}>{s.name}</div></Rise>
                {runners.map((r, j) => {
                  const e = run(d, QNX, s.id)?.each?.find((x) => x.runner === r);
                  return (
                    <Rise key={r} at={14 + i * 6 + j * 3}>
                      <div style={{ height: 76, borderRadius: 16, background: 'rgba(74,210,149,.16)', border: `1px solid ${theme.ok}`, display: 'grid', placeItems: 'center', font: `600 34px ${theme.font}`, color: theme.ok }}>
                        {e ? fmt(e.misses) : ''}
                      </div>
                    </Rise>
                  );
                })}
              </React.Fragment>
            ))}
          </div>
        </div>
      </div>
    </Stage>
  );
};

// 10. The rich side kept answering through its own hog
const Alive: React.FC<P> = () => {
  const d = useData();
  const rows = [
    { k: QNX, t: 'QNX 8.0, SCHED_SPORADIC', c: theme.lime },
    { k: FIFO, t: 'Linux, SCHED_FIFO', c: theme.ink3 },
  ];
  const idle = run(d, QNX, 'idle')?.requests ?? 1;
  return (
    <Stage>
      <Kicker>During the rich side's own CPU hog</Kicker>
      <Rise at={6}><Big size={84} style={{ marginTop: 22 }}>Requests the rich side still answered</Big></Rise>
      <div style={{ marginTop: 70, display: 'flex', flexDirection: 'column', gap: 40 }}>
        {rows.map((r, i) => {
          const v = run(d, r.k, 'hog')?.requests ?? 0;
          return (
            <Rise key={r.k} at={20 + i * 16}>
              <Label size={28} color={theme.ink}>{r.t}</Label>
              <div style={{ display: 'flex', alignItems: 'center', gap: 30, marginTop: 14 }}>
                <Bar frac={Math.min(1, v / idle)} at={24 + i * 16} color={r.c} width={1300} />
                <div style={{ font: `600 60px ${theme.font}` }}>{fmt(v)}</div>
              </div>
            </Rise>
          );
        })}
      </div>
      <Rise at={70}><Label size={24}>{`Out of about ${fmt(idle)} in 30 seconds when idle`}</Label></Rise>
    </Stage>
  );
};

// 11. The same code on Linux: every scenario, missed ticks per policy
const LinuxTable: React.FC<P> = () => {
  const d = useData();
  const cols = [
    { k: QNX, t: 'QNX 8.0' },
    { k: FIFO, t: 'Linux FIFO' },
    { k: DEADLINE, t: 'Linux DEADLINE' },
  ];
  return (
    <Stage>
      <Kicker>The identical code on Linux</Kicker>
      <Rise at={6}><Big size={80} style={{ marginTop: 22 }}>Missed ticks, median of three runners</Big></Rise>
      <div style={{ display: 'grid', gridTemplateColumns: '460px repeat(3, 360px)', gap: 16, marginTop: 50, alignItems: 'center' }}>
        <div />
        {cols.map((c) => <Label key={c.k} size={24} color={theme.ink}>{c.t}</Label>)}
        {(d?.scenarios ?? []).map((s, i) => (
          <React.Fragment key={s.id}>
            <Rise at={14 + i * 8}><div style={{ font: `500 28px ${theme.font}` }}>{s.name}</div></Rise>
            {cols.map((c, j) => {
              const m = run(d, c.k, s.id)?.misses ?? 0;
              const bad = m > 0;
              return (
                <Rise key={c.k} at={18 + i * 8 + j * 4}>
                  <div style={{ height: 74, borderRadius: 16, display: 'grid', placeItems: 'center', font: `600 36px ${theme.font}`, color: bad ? theme.red : theme.ok, background: bad ? 'rgba(255,107,107,.14)' : 'rgba(74,210,149,.12)', border: `1px solid ${bad ? theme.red : 'rgba(74,210,149,.5)'}` }}>
                    {fmt(m)}
                  </div>
                </Rise>
              );
            })}
          </React.Fragment>
        ))}
      </div>
    </Stage>
  );
};

// 12. QNX's own kernel tracer: ready to running
const Trace: React.FC<P> = () => {
  const d = useData();
  const lines = useLines('real/trace.txt');
  const pid = useLines('real/trace-pid.txt')[0];
  const q = d?.systems[QNX]?.kernel_trace?.ready_to_running_us;
  const l = d?.systems[FIFO]?.kernel_trace?.ready_to_running_us;
  const max = Math.max(q?.p99 ?? 1, l?.p99 ?? 1);
  return (
    <Stage>
      <Kicker>QNX's kernel event trace, during the CPU hog (safety loop in blue)</Kicker>
      <Rise at={6}><Big size={80} style={{ marginTop: 22 }}>Ready to running, 99 times in 100</Big></Rise>
      <div style={{ display: 'flex', gap: 56, marginTop: 50, alignItems: 'center' }}>
        <Rise at={12}><Terminal title="traceprinter" lines={lines} at={14} perFrame={1.5} rows={12} width={820} size={17} mark={(x) => (pid && x.includes(`pid:${pid} `) ? theme.lime : undefined)} /></Rise>
        <div style={{ display: 'flex', flexDirection: 'column', gap: 44 }}>
          {[{ t: 'QNX 8.0', v: q?.p99, c: theme.lime }, { t: 'Linux, SCHED_FIFO (ftrace)', v: l?.p99, c: theme.ink3 }].map((r, i) => (
            <Rise key={r.t} at={30 + i * 14}>
              <Label size={26} color={theme.ink}>{r.t}</Label>
              <div style={{ display: 'flex', alignItems: 'center', gap: 26, marginTop: 12 }}>
                <Bar frac={(r.v ?? 0) / max} at={34 + i * 14} color={r.c} width={520} height={56} />
                <div style={{ font: `600 52px ${theme.font}` }}>{r.v !== undefined ? `${String(r.v)} µs` : ''}</div>
              </div>
            </Rise>
          ))}
        </div>
      </div>
    </Stage>
  );
};

// 13. Honest: Linux held when the rich side had no real-time priority at all
const Honest: React.FC<P> = () => {
  const d = useData();
  const total = faultIds(d).reduce((a, s) => a + (run(d, OTHER, s.id)?.misses ?? 0), 0);
  return (
    <Stage>
      <Kicker>What we disclose</Kicker>
      <div style={{ display: 'flex', gap: 48, marginTop: 50 }}>
        <Rise at={6}>
          <Glass strong style={{ width: 780, padding: 60, boxSizing: 'border-box' }}>
            <Label>Linux, rich side as an ordinary process</Label>
            <Big size={200} color={theme.ok} style={{ marginTop: 14 }}>{fmt(total)}</Big>
            <Body>missed ticks across the five faults</Body>
          </Glass>
        </Rise>
        <Rise at={40}>
          <Glass strong style={{ width: 780, padding: 60, boxSizing: 'border-box' }}>
            <Label color={theme.red}>The cost</Label>
            <Big size={72} style={{ marginTop: 20 }}>The interface can never be real time</Big>
            <Body style={{ marginTop: 28 }}>On QNX, SCHED_SPORADIC gives it real time priority and still bounds it.</Body>
          </Glass>
        </Rise>
      </div>
    </Stage>
  );
};

// 14. How it ran
const Setup: React.FC<P> = () => (
  <Stage>
    <Kicker>How it ran</Kicker>
    <Rise at={6}><Big size={84} style={{ marginTop: 22 }}>The same machine for both</Big></Rise>
    <div style={{ display: 'flex', gap: 20, marginTop: 60, flexWrap: 'wrap', maxWidth: 1600 }}>
      {['QEMU/KVM on GitHub runners', '1 vCPU and 1 GB each', 'The vCPU on a CPU of its own', 'The same KVM halt polling', 'Three runners, median shown'].map((t, i) => (
        <Rise key={t} at={20 + i * 10}><Chip>{t}</Chip></Rise>
      ))}
    </div>
    <Rise at={80}><Label size={26}>Every setting is in the README</Label></Rise>
  </Stage>
);

const Close: React.FC<P> = () => (
  <Center style={{ flexDirection: 'column' }}>
    <BlurText text="Safety Island" at={4} style={{ font: `600 160px ${theme.font}`, color: theme.ink, letterSpacing: '-.03em' }} />
    <Rise at={28}><div style={{ font: `400 40px ${theme.font}`, color: theme.ink2, marginTop: 30 }}>Built with QNX's tools. On QNX, the deadline held.</div></Rise>
    <Rise at={48}><div style={{ marginTop: 60, transform: 'scale(1.35)' }}><Chip on>See It on GitHub</Chip></div></Rise>
    <Rise at={56}><div style={{ font: `500 32px ${theme.mono}`, color: theme.ink, marginTop: 28 }}>github.com/asiyetajwa/safety-island</div></Rise>
    <Rise at={64}><Label size={26}>Built for the QNX Global Hackathon</Label></Rise>
  </Center>
);

export const SCENE_COMPONENTS: Record<SceneId, React.FC<P>> = {
  hook: Hook, two: Two, priority: Priority, title: Title, loop: Loop, budget: Budget, supervise: Supervise, attack: Attack,
  held: Held, alive: Alive, linux: LinuxTable, trace: Trace, honest: Honest, setup: Setup, close: Close,
};
