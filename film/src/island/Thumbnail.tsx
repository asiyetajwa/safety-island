import React from 'react';
import { AbsoluteFill } from 'remotion';
import { ensureFonts, theme } from '../theme';
import { Chip, Room } from './kit';

// The YouTube thumbnail (1920x1080). Its figures are the film's: 0 missed ticks in 18 runs on QNX 8.0 (results/RESULTS.md).
export const Thumbnail: React.FC = () => {
  ensureFonts();
  const cells = Array.from({ length: 18 }, (_, i) => i);
  return (
    <AbsoluteFill style={{ fontFamily: theme.font, color: theme.ink }}>
      <Room />
      <AbsoluteFill style={{ padding: '110px 130px', boxSizing: 'border-box', display: 'flex', flexDirection: 'column', justifyContent: 'space-between' }}>
        <div>
          <div style={{ transform: 'scale(1.5)', transformOrigin: 'left top' }}><Chip on>QNX 8.0</Chip></div>
          <div style={{ font: `600 200px/0.98 ${theme.font}`, letterSpacing: '-.035em', marginTop: 70 }}>Safety Island</div>
        </div>
        <div style={{ display: 'flex', alignItems: 'flex-end', gap: 70 }}>
          <div style={{ font: `600 330px/0.8 ${theme.font}`, color: theme.ok, letterSpacing: '-.04em' }}>0</div>
          <div style={{ paddingBottom: 6 }}>
            <div style={{ font: `600 76px/1.05 ${theme.font}` }}>missed ticks</div>
            <div style={{ font: `500 52px/1.2 ${theme.font}`, color: theme.ink2, marginTop: 10 }}>in 18 runs, idle and under attack</div>
            <div style={{ display: 'flex', gap: 12, marginTop: 34 }}>
              {cells.map((i) => <div key={i} style={{ width: 44, height: 44, borderRadius: 10, background: 'rgba(74,210,149,.2)', border: `2px solid ${theme.ok}` }} />)}
            </div>
          </div>
        </div>
      </AbsoluteFill>
    </AbsoluteFill>
  );
};
