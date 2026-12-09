// Copies the dashboard's figures (dashboard/data.js, written by harness/collect.py) into public/data.json for the film,
// so no number on screen is typed by hand.
import { readFileSync, writeFileSync } from 'node:fs';
const src = readFileSync('../dashboard/data.js', 'utf8');
const data = JSON.parse(src.slice(src.indexOf('=') + 1).trim().replace(/;$/, ''));
writeFileSync('public/data.json', JSON.stringify(data));
console.log('public/data.json from', data.label);
