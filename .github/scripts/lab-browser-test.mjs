// Headless Chrome test of the Candy lab over the DevTools protocol (Node 22+, no npm packages).
// Usage: CHROME=/path/to/chrome node lab-browser-test.mjs http://localhost:8080/ [screenshot.png]
import { spawn } from 'node:child_process';
import { mkdtempSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const url = process.argv[2] || 'http://localhost:8080/';
const shot = process.argv[3] || 'lab-test.png';
const chrome = process.env.CHROME || 'google-chrome';
const port = 9300 + Math.floor(Math.random() * 500);
const proc = spawn(chrome, ['--headless=new', `--remote-debugging-port=${port}`, '--no-sandbox', '--no-first-run',
  '--autoplay-policy=no-user-gesture-required', '--use-fake-ui-for-media-stream', '--window-size=1280,1000',
  `--user-data-dir=${mkdtempSync(join(tmpdir(), 'candy-'))}`, 'about:blank'], { stdio: 'ignore' });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let failures = 0;
const check = (ok, msg) => { console.log((ok ? '  ok   ' : '  FAIL ') + msg); if (!ok) failures++; };

let pages;
// a cold runner can take a while to start Chrome: wait up to 30 s for a page target
let page;
for (let i = 0; i < 150 && !page; i++) {
  try { pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json(); page = pages.find((p) => p.type === 'page'); } catch { /* not up yet */ }
  if (!page) await sleep(200);
}
if (!page) { console.log('  FAIL Chrome did not start (' + chrome + ')'); proc.kill('SIGKILL'); process.exit(1); }
const ws = new WebSocket(page.webSocketDebuggerUrl);
await new Promise((r) => (ws.onopen = r));
let id = 0; const waiting = new Map(); const errors = [];
ws.onmessage = (e) => {
  const m = JSON.parse(e.data);
  if (m.id && waiting.has(m.id)) { waiting.get(m.id)(m); waiting.delete(m.id); }
  if (m.method === 'Runtime.exceptionThrown') errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
  if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'error') errors.push(m.params.args.map((a) => a.value ?? a.description).join(' '));
};
const cmd = (method, params = {}) => new Promise((r) => { const i = ++id; waiting.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
const js = async (expr) => {
  const r = await cmd('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.result?.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description || 'eval failed');
  return r.result?.result?.value;
};

try {
  await cmd('Runtime.enable'); await cmd('Page.enable');
  await cmd('Page.navigate', { url });
  await sleep(1500);
  check(await js(`document.title`) === 'Epsilon Candy Lab', 'lab page loads');

  // presets come from the engine itself
  const pre = await js(`(() => { const sel = document.getElementById('preset'); return { n: sel.options.length, first: sel.options[0]?.text }; })()`);
  check(pre.n >= 8 && pre.first === 'Candy Shop', `factory presets loaded from the wasm (${pre.n})`);
  await js(`(() => { const sel = document.getElementById('preset'); sel.value = '2'; sel.onchange(); })()`);
  check(await js(`document.getElementById('every').value`) === '1', 'Drill Glitch preset applies (every bar)');
  await js(`(() => { const sel = document.getElementById('preset'); sel.value = '0'; sel.onchange(); })()`);

  // every bar, always: lots of moves quickly
  await js(`(() => { const d = document.getElementById('density'); d.value = 100; d.oninput();
                     const e = document.getElementById('every'); e.value = '1'; e.onchange(); })()`);
  await js(`document.getElementById('play').click()`);
  await sleep(9000);
  const st = await js(`(() => { const s = window.__candyLab; return { status: s.status, sr: s.ctx.sampleRate, state: s.ctx.state, log: document.getElementById('log').childElementCount }; })()`);
  console.log('  status', JSON.stringify(st));
  check(st && st.state === 'running', 'AudioContext running');
  check(st && st.status && st.status[6] >= 3, `engine fired moves in the browser (${st?.status?.[6]})`);
  check(st && st.log >= 3, `candy log filled (${st?.log})`);
  check(st && st.status && st.status[13] >= 1, `sprinkles landed on hits (${st?.status?.[13]})`);
  const level = await js(`(() => { const a = window.__candyLab.analyser, d = new Float32Array(a.fftSize); a.getFloatTimeDomainData(d);
                           let p = 0, bad = 0; for (const v of d) { if (!Number.isFinite(v)) bad++; p = Math.max(p, Math.abs(v)); } return { p, bad }; })()`);
  check(level.bad === 0 && level.p > 0.01 && level.p <= 1.0, `output audible and finite (peak ${level.p.toFixed(3)})`);

  // play a move from the keyboard (Q = slot 0), check it is the one playing, then release it
  const played = await js(`(async () => {
      const fx = window.__candyLab.info.wheel[0];
      document.dispatchEvent(new KeyboardEvent('keydown', { key: 'q', code: 'KeyQ' }));
      await new Promise(r => setTimeout(r, 250));
      const during = window.__candyLab.status[2], reason = window.__candyLab.status[5];
      document.dispatchEvent(new KeyboardEvent('keyup', { key: 'q', code: 'KeyQ' }));
      await new Promise(r => setTimeout(r, 250));
      return { fx, during, reason, after: window.__candyLab.status[2], panel: document.getElementById('mvName').textContent };
    })()`);
  console.log('  keyboard', JSON.stringify(played));
  check(played.during === played.fx && played.reason === 6, 'key Q plays the first slice (PLAYED)');
  check(played.after !== played.fx, 'key release ends the move');
  check(played.panel === 'STUTTER', 'the played move shows in the MOVE panel');
  await js(`(() => { const a = document.getElementById('mvAmt'); a.value = 40; a.oninput(); })()`);
  check(await js(`document.getElementById('mvAmtOut').textContent`) === '40 %', 'AMOUNT slider works');

  await js(`window.__candyFire()`);
  await sleep(300);
  const shotData = await cmd('Page.captureScreenshot', { format: 'png' });
  writeFileSync(shot, Buffer.from(shotData.result.data, 'base64'));
  await js(`document.getElementById('play').click()`);

  // offline render twice: LOCK must make them identical
  const r = await js(`(async () => {
      const lab = window.__candyLab, out = [];
      for (let k = 0; k < 2; k++) { document.getElementById('render').click();
        const before = window.__candyLastRender; for (let t = 0; t < 400 && window.__candyLastRender === before; t++) await new Promise(r => setTimeout(r, 50));
        out.push(window.__candyLastRender); }
      const a = out[0].getChannelData(0), b = out[1].getChannelData(0);
      let same = a.length === b.length, peak = 0, bad = 0;
      for (let i = 0; i < a.length; i++) { if (a[i] !== b[i]) same = false; if (!Number.isFinite(a[i])) bad++; peak = Math.max(peak, Math.abs(a[i])); }
      return { len: a.length, same, peak, bad, sr: out[0].sampleRate }; })()`);
  console.log('  render', JSON.stringify(r));
  check(r.len > r.sr * 10 && r.bad === 0 && r.peak > 0.05 && r.peak <= 1.0, 'offline render of 8 bars is sane');
  check(r.same, 'two LOCKed renders are sample-identical');
  // upload: put a WAV in the LOAD AUDIO file input the way a user's pick does
  const sr = 44100, n = sr * 4, wav = Buffer.alloc(44 + n * 2);
  wav.write('RIFF', 0); wav.writeUInt32LE(36 + n * 2, 4); wav.write('WAVEfmt ', 8); wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20);
  wav.writeUInt16LE(1, 22); wav.writeUInt32LE(sr, 24); wav.writeUInt32LE(sr * 2, 28); wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34);
  wav.write('data', 36); wav.writeUInt32LE(n * 2, 40);
  for (let i = 0; i < n; i++) wav.writeInt16LE(Math.round(9000 * Math.sin(i * 2 * Math.PI * 110 / sr) * (i % 10000 < 3000 ? 1 : 0.2)), 44 + i * 2);
  const wavPath = resolve(mkdtempSync(join(tmpdir(), 'candy-wav-')), 'my loop.wav');
  writeFileSync(wavPath, wav);
  check(await js(`!!document.getElementById('loadBtn') && document.getElementById('loadBtn').htmlFor === 'file'`), 'LOAD AUDIO button is wired to the file input');
  const doc = await cmd('DOM.getDocument', {});
  const q = await cmd('DOM.querySelector', { nodeId: doc.result.root.nodeId, selector: '#file' });
  await cmd('DOM.setFileInputFiles', { nodeId: q.result.nodeId, files: [wavPath] });
  let up = null;
  for (let t = 0; t < 50; t++) {
    up = await js(`({ status: document.getElementById('status').textContent, source: document.getElementById('source').value,
                     playing: window.__candyLab.playing, dur: window.__candyLab.fileBuf ? window.__candyLab.fileBuf.duration : 0 })`);
    if (up.dur > 0 && up.playing) break;
    await sleep(100);
  }
  console.log('  upload', JSON.stringify(up));
  check(up.dur > 3.9 && up.source === 'file' && up.playing && up.status.includes('my loop.wav'), 'uploaded audio decodes and plays');

  check(errors.length === 0, 'no page errors' + (errors.length ? ': ' + errors.join(' | ') : ''));
} catch (err) {
  check(false, 'test crashed: ' + err.message);
} finally {
  ws.close(); proc.kill('SIGKILL');
}
console.log(failures ? `${failures} FAILURE(S)` : 'ALL PASSED');
process.exit(failures ? 1 : 0);
