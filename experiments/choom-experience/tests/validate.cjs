'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const html = fs.readFileSync(path.join(__dirname, '..', 'index.html'), 'utf8');
const script = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(x => x[1]).join('\n');
test('inline application script parses', () => { assert.ok(script.length > 1000); new Function(script); });
test('all core CHOOM surfaces are present', () => {
  for (const s of ['LOCAL LIBRARY','DECK A','DECK B','MIXER','EFFECTS RACK','TRACK / ANALYSIS','WORKSPACE','SHARED MUSICAL VIEW']) assert.ok(html.includes(s), s);
});
test('two decks expose independent transport and performance controls', () => {
  for (const s of ['playA','playB','tempoA','tempoB','syncA','syncB','cueA','cueB','loopA','loopB','revA','revB']) assert.ok(html.includes('id="'+s+'"'), s);
});
test('honest simulation and analysis limits are disclosed', () => {
  for (const s of ['UI / STATE SIMULATION ONLY','audio is not decoded or played','Semantic sections','not calculated from an audio file']) assert.ok(html.includes(s), s);
});
test('no remote script, stylesheet or fetch dependency is introduced', () => {
  assert.doesNotMatch(html, /<script[^>]+src=["']https?:|<link[^>]+href=["']https?:|fetch\s*\(/i);
});