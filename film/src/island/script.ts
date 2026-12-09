// Safety Island, the hackathon film. Narrated by the hackathon narrator ("Brian", ElevenLabs), every line recorded
// with its neighbours as context and checked word for word by scripts/takes.mjs. Every number on screen and in the
// narration comes from results/RESULTS.md (harness/collect.py); numbers are spoken as a person says them. Copy rules:
// first person plural, the problem we hit ourselves first, no em dashes, Title Case calls to action.
// Figures spoken here are from run 48303809400 (results/RESULTS.md).

export const SCENES = [
  { id: 'hook', voiceover: 'We build software that sits beside safety critical code, and we kept running into the same worry.', minSeconds: 6 },
  { id: 'two', voiceover: 'On one side, a loop that must never be late. On the other, ordinary code that will one day hang, crash, or eat the CPU.', minSeconds: 7 },
  { id: 'priority', voiceover: 'The user interface wants real time priority to feel responsive. Give it that, and one bug can steal the processor from the loop that keeps a patient safe.', minSeconds: 8 },
  { id: 'title', voiceover: 'So we built Safety Island, on QNX eight point oh.', minSeconds: 5 },
  { id: 'loop', voiceover: 'A simulated infusion pump\'s dosing loop runs a thousand times a second, woken by a timer pulse on its own channel. Its only door is a resource manager, so the rest of the system can reach it only by message.', minSeconds: 10 },
  { id: 'budget', voiceover: 'The rich side gets real time priority, but only inside a budget. QNX\'s sporadic scheduler gives it two milliseconds in every ten, then makes it an ordinary process.', minSeconds: 9 },
  { id: 'supervise', voiceover: 'QNX\'s launch and monitoring service watches its heartbeat, and restarts it when it hangs or dies.', minSeconds: 6 },
  { id: 'attack', voiceover: 'Then we attacked it: a CPU hog inside the rich side and another beside it, a memory flood, a hang, and a crash loop. Thirty seconds each, with every tick measured.', minSeconds: 7 },
  { id: 'held', voiceover: 'On QNX, across six scenarios on three machines, the safety loop missed no tick. Eighteen runs, and every one at zero.', minSeconds: 7 },
  { id: 'alive', voiceover: 'And the rich side survived its own hog. Inside its budget, it kept answering.', minSeconds: 5 },
  { id: 'linux', voiceover: 'Then we ran the identical code on Linux. With its real time FIFO policy, the loop missed ticks in four of the five faults. With its deadline scheduler, the memory flood cost nearly seven thousand ticks.', minSeconds: 10 },
  { id: 'trace', voiceover: 'QNX\'s own kernel tracer shows the scheduler at work. From ready to running, the safety loop waited six microseconds or less, ninety nine times in a hundred.', minSeconds: 8 },
  { id: 'honest', voiceover: 'Linux held when the rich side got no real time priority at all. That works, but it is the design where the interface can never be real time.', minSeconds: 8 },
  { id: 'setup', voiceover: 'These runs are virtual machines on cloud runners, set up the same way for QNX and Linux. The read me says exactly how.', minSeconds: 6 },
  { id: 'close', voiceover: 'Safety Island. Built with QNX\'s tools, and on QNX, the deadline held.', minSeconds: 6 },
] as const;

export type SceneId = (typeof SCENES)[number]['id'];
