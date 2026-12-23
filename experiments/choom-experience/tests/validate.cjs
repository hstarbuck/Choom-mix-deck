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
const fieldStudy = fs.readFileSync(path.join(__dirname, '..', 'field-study.html'), 'utf8');
const fieldScript = fieldStudy.split('<script>')[1].split('</script>')[0];
test('shared field study inline script parses', () => { assert.ok(fieldScript.length > 1000); new Function(fieldScript); });
test('shared field study uses one field and integrated collection/deck surfaces', () => {
  for (const s of ['SHARED MUSICAL FIELD','THE WALL / LIVE FIELD','COLLECTION','DECK A','DECK B','BLEND','double-click to load']) assert.ok(fieldStudy.includes(s), s);
  for (const s of ['TRACK / ANALYSIS','LOCAL LIBRARY','MIXER','EFFECTS RACK']) assert.ok(!fieldStudy.includes(s), s);
});
test('shared field study keeps demo boundaries explicit and has no remote dependencies', () => {
  for (const s of ['simulation','not calculated','A musical object']) assert.ok(fieldStudy.includes(s), s);
  assert.ok(!fieldStudy.includes('fetch('));
  assert.ok(!fieldStudy.includes('https://'));
});

const workshop = fs.readFileSync(path.join(__dirname, '..', 'workshop.html'), 'utf8');
const workshopScript = workshop.split('<script>')[1].split('</script>')[0];
test('comparative workshop inline application script parses', () => {
  assert.ok(workshopScript.length > 5000);
  new Function(workshopScript);
});
test('workshop contains three genuinely different interaction models', () => {
  for (const s of ['FIELD / SPATIAL EXPLORATION','FLOW / TEMPORAL EXPLORATION','RELATIONS / COMPARATIVE EXPLORATION','drawField','drawFlow','drawRelations']) assert.ok(workshop.includes(s), s);
  assert.match(workshop, /if\(mode==="field"\)drawField/);
  assert.match(workshop, /if\(mode==="flow"\)drawFlow/);
  assert.match(workshop, /if\(mode==="relations"\)drawRelations/);
});
test('workshop preserves shared object selection and independent deck ownership across modes', () => {
  for (const s of ['function select(i)','function load(d)','deck.A.track','deck.B.track','setMode(b.dataset.mode)','COLLECTION / SAME ENVIRONMENT']) assert.ok(workshop.includes(s), s);
});
test('workshop discloses synthetic data and has no remote runtime dependencies', () => {
  for (const s of ['synthetic','illustrative','DEMO FEATURES']) assert.ok(workshop.toLowerCase().includes(s.toLowerCase()), s);
  assert.doesNotMatch(workshop, /<script[^>]+src=["']https?:|<link[^>]+href=["']https?:|fetch\s*\(/i);
});

test('Windows workshop launcher opens the local HTML without PowerShell', () => {
  const launcher = fs.readFileSync(path.join(__dirname, '..', 'RUN-WORKSHOP.cmd'), 'utf8');
  assert.match(launcher, /start "" "%~dp0workshop.html"/);
  assert.doesNotMatch(launcher, /powershell/i);
});

test('legacy field study deck ownership renderer is not swallowed by escaped comment text', () => {
  assert.ok(fieldStudy.includes("<!-- Synthetic spatial positions and forms are illustrative, not calculated from audio. -->\n<main"));
  assert.ok(fieldStudy.includes("// Deck ownership is shown as a restrained ring around the loaded object; no spokes or centre connections.\nfor(let d of [\"A\",\"B\"])"));
});
