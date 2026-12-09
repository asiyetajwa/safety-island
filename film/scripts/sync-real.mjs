// Copies real files into public/real for the film: the QPLMS configuration and its slog2 log from the hang run,
// the QNX kernel trace (traceprinter) from the hog run, and the source lines the film shows. Nothing is typed by hand.
// Usage: node scripts/sync-real.mjs ../results/raw/<run>/runner-1
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { gunzipSync } from 'node:zlib';
const dir = process.argv[2];
if (!dir) throw new Error('usage: sync-real.mjs <results/raw/run/runner-N>');
mkdirSync('public/real', { recursive: true });
const put = (name, text) => { writeFileSync(`public/real/${name}`, text.endsWith('\n') ? text : `${text}\n`); console.log('public/real/' + name); };
const lines = (f, a, b) => readFileSync(f, 'utf8').split('\n').slice(a - 1, b).join('\n');

put('plms.cfg', readFileSync(`${dir}/qnx.jsonl.hang.plms.cfg`, 'utf8').split('\n').filter((l) => !l.startsWith('//')).join('\n'));
put('slog2.txt', readFileSync(`${dir}/qnx.jsonl.hang.slog2`, 'utf8').split('\n')
  .filter((l) => /FAIL_HB|Starting component|stop reason/.test(l)).slice(0, 40)
  .map((l) => l.replace(/^(\S+ \S+ \S+)\s+\S+\s+\S+\s+\d+\s+/, '$1  ')).join('\n'));
const trace = gunzipSync(readFileSync(`${dir}/qnx.jsonl.hog.txt.gz`)).toString('utf8').split('\n');
const at = trace.findIndex((l) => l.includes('island-safety'));
const safetyPid = (trace.slice(Math.max(0, at - 3), at + 1).join('\n').match(/^\s*pid:(\d+)\s*$/m) ?? [])[1];
if (!safetyPid) throw new Error('island-safety pid not found in the trace');
put('trace-pid.txt', safetyPid);
put('trace.txt', trace.slice(at, at + 400).filter((l) => /THREADY|THRUNNING/.test(l)).map((l) => l.trimEnd()).join('\n'));
put('safety.c', lines('../src/safety.c', 186, 212));
put('budget.c', lines('../src/budget.c', 40, 52));
put('safety.log', readFileSync(`${dir}/qnx.jsonl.log`, 'utf8').split('\n').slice(0, 2).join('\n'));
