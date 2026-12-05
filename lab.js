// Epsilon Candy lab - UI and audio graph. The DSP is the plugin's C++ engine in candy.wasm.
import { makeDemo } from './demo.js?v=189b455';

const FAMILY = ['#ff5fa2', '#4fd2ff', '#a98bff', '#ffbe5c'];
const FAMILY_NAME = ['RHYTHM', 'SPACE', 'PITCH + SPEED', 'TONE'];
const REASONS = ['', 'BUSY BAR', 'SPACE COMING', 'SUSTAINED', 'BY HAND', 'DICE', 'PLAYED'];
const SPRINKLES = ['ECHO', 'SPACE', 'PAN', 'CHOP'];
const KEYS = 'QWERTYUIASDFGHJK';            // computer keys for wheel slots 0..15
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const MOVE_TIPS = [
  'Grabs the last hit and ratchets it, 1/8 to 1/16 to 1/32.', 'The bar plays backwards with its own reverb, swelling into the downbeat.',
  'Turntable brake with wow; the tone closes as it slows.', 'The turnaround flies into a dotted-1/8 ping-pong echo that keeps ringing.',
  'A resonant high-pass climbs, then the full mix slams back on the one.', 'Sample rate and bits fall apart, then snap back.',
  'Spectral freeze: the moment before becomes a shimmering pad.', 'Granular riser: the audio glides up an octave into the drop.',
  'A stutter where every 1/16 repeat climbs a semitone.', 'A 16-step trance gate chops the turnaround into a rhythm.',
  'The sound bounces left and right, faster and faster.', 'A jet-plane flanger whoosh.',
  'DJ spin-back: the audio spins backwards, faster and higher.', 'The pitch dives an octave and the top closes, like slow motion.',
  'A resonant low-pass sinks the sound, then it surfaces on the one.', 'Squeezed into a small, driven radio speaker.'];
const SMALL_KNOBS = [
  { id: 'mix', name: 'Mix', min: 0, max: 100, step: 1, value: 100, unit: ' %', send: (v) => v / 100 },
  { id: 'tail', name: 'Tail', min: 0, max: 100, step: 1, value: 30, unit: ' %', send: (v) => v / 100 },
  { id: 'duck', name: 'Duck', min: 0, max: 100, step: 1, value: 50, unit: ' %', send: (v) => v / 100 },
  { id: 'combo', name: 'Combo', min: 0, max: 100, step: 1, value: 25, unit: ' %', send: (v) => v / 100 },
  { id: 'variation', name: 'Variation', min: 1, max: 99, step: 1, value: 1, unit: '', send: (v) => v },
  { id: 'output', name: 'Output', min: -18, max: 6, step: 0.1, value: 0, unit: ' dB', send: (v) => v },
];
const HERO_KNOBS = [
  { id: 'density', value: 65, unit: ' %', send: (v) => v / 100 },
  { id: 'sprinkles', value: 25, unit: ' %', send: (v) => v / 100 },
];

const $ = (id) => document.getElementById(id);
const state = { params: {}, ctx: null, node: null, src: null, analyser: null, playing: false, wasm: null, fileBuf: null, mic: null,
                status: null, lastFired: 0, lastSprinkles: 0, ppq: 0, info: null, enabled: new Set(), hover: -1, sparkle: 0, lastSpr: 0, firePulse: 0,
                selected: 0, amount: new Array(16).fill(100), held: new Set() };

// ---------------------------------------------------------------- header wave (Brand Kit v3)
{
  let d = 'M0 4';
  for (let i = 1; i <= 48; i++) { const t = i / 48; d += ` L${(t * 110).toFixed(2)} ${(4 + Math.sin(t * Math.PI * 4) * 2.2 * (1 - t * 0.6)).toFixed(2)}`; }
  $('wave').setAttribute('d', d);
}

// ---------------------------------------------------------------- engine info (moves, wheel order, presets) from the wasm
async function loadWasm() {
  if (!state.wasm) {
    const r = await fetch(new URL('candy.wasm?v=189b455', import.meta.url));
    if (!r.ok) throw new Error('candy.wasm not found (' + r.status + ')');
    state.wasm = await r.arrayBuffer();
  }
  return state.wasm;
}
async function loadInfo() {
  const m = await WebAssembly.instantiate(await loadWasm(), { wasi_snapshot_preview1: { fd_close: () => 0, fd_seek: () => 0, fd_write: () => 0 } });
  const ex = m.instance.exports; ex._initialize();
  const p = ex.candy_info_json(), mem = new Uint8Array(ex.memory.buffer);
  let e = p; while (mem[e]) e++;
  return JSON.parse(new TextDecoder().decode(mem.slice(p, e)));
}

// ---------------------------------------------------------------- controls
function send(param, value) { state.params[param] = value; if (state.node) state.node.port.postMessage({ param, value }); }

function makeRange(k, el, out) {
  el.min = k.min ?? 0; el.max = k.max ?? 100; el.step = k.step ?? 1; el.value = k.value;
  const upd = () => { const v = Number(el.value); out.textContent = ((k.step ?? 1) < 1 ? v.toFixed(1) : v) + k.unit; send(k.id, k.send(v)); };
  el.oninput = upd; upd();
  return (v) => { el.value = v; upd(); };
}
const setters = {};
for (const k of HERO_KNOBS) setters[k.id] = makeRange(k, $(k.id), $(k.id + 'Out'));
for (const k of SMALL_KNOBS) {
  const d = document.createElement('div'); d.className = 'knob';
  d.innerHTML = `<label>${k.name.toUpperCase()}<output></output></label><input type="range">`;
  $('knobs').appendChild(d);
  setters[k.id] = makeRange(k, d.querySelector('input'), d.querySelector('output'));
}
for (const id of ['smart', 'lock']) {
  $(id).onclick = () => { $(id).classList.toggle('on'); send(id, $(id).classList.contains('on')); };
  state.params[id] = true;
}
setters.smart = (v) => { $('smart').classList.toggle('on', v); send('smart', v); };
$('every').onchange = () => send('every', Number($('every').value));
$('length').onchange = () => send('length', Number($('length').value));
setters.every = (v) => { $('every').value = String(v); send('every', v); };
setters.length = (v) => { $('length').value = String(v); send('length', v); };
$('bpmIn').onchange = () => { send('bpm', Number($('bpmIn').value)); if (state.playing) restart(); };
send('every', 2); send('length', 1); send('bpm', 140);

function setMove(f, on) { if (on) state.enabled.add(f); else state.enabled.delete(f); send('move' + f, on); if (f === state.selected) showMove(); }
function setAmount(f, v) { state.amount[f] = v; send('amt' + f, v / 100); if (f === state.selected) showMove(); }
function slotOf(fx) { return state.info.wheel.indexOf(fx); }
function showMove() {
  if (!state.info) return;
  const f = state.selected, m = state.info.moves[f], hue = FAMILY[m.family], slot = slotOf(f), note = 60 + slot;
  $('mvName').textContent = m.name; $('mvName').style.color = hue;
  $('mvFam').textContent = FAMILY_NAME[m.family]; $('mvFam').style.color = hue;
  $('mvKey').textContent = KEYS[slot]; $('mvMidi').textContent = NOTE_NAMES[note % 12] + (Math.floor(note / 12) - 2);
  $('mvDesc').textContent = MOVE_TIPS[f];
  $('mvOn').classList.toggle('on', state.enabled.has(f));
  $('mvAmt').value = state.amount[f]; $('mvAmtOut').textContent = state.amount[f] + ' %';
  $('movePanel').style.setProperty('--mv', hue);
}
function selectMove(f) { state.selected = f; showMove(); }
$('mvOn').onclick = () => setMove(state.selected, !state.enabled.has(state.selected));
$('mvAmt').oninput = () => setAmount(state.selected, Number($('mvAmt').value));
function playMove(fx) { ensureAudio().then(() => state.node.port.postMessage({ trigger: fx })); }
function releaseMove(fx) { state.node?.port.postMessage({ release: fx }); }
function fire() { state.firePulse = 1; ensureAudio().then(() => state.node.port.postMessage({ fire: true })); }

function applyPreset(i) {
  const p = state.info.presets[i];
  $('preset').value = String(i);
  $('blurb').textContent = p.blurb;
  setters.density(Math.round(p.density * 100)); setters.sprinkles(Math.round(p.sprinkles * 100));
  setters.mix(Math.round(p.mix * 100)); setters.tail(Math.round(p.tail * 100)); setters.duck(Math.round(p.duck * 100));
  setters.combo(Math.round(p.combo * 100)); setters.variation(p.variation);
  setters.every(p.every); setters.length(p.length); setters.smart(p.smart);
  state.info.moves.forEach((_, f) => { setMove(f, ((p.moves >>> f) & 1) === 1); setAmount(f, 100); });
  showMove();
}

$('bypass').onclick = () => { $('bypass').classList.toggle('on'); if (state.node) state.node.port.postMessage({ bypass: $('bypass').classList.contains('on') }); };
$('play').onclick = () => (state.playing ? stop() : play());
$('render').onclick = render;
$('source').onchange = () => {
  if ($('source').value === 'file') {
    if (state.fileBuf) { if (state.playing) restart(); }
    else { setStatus('Tap LOAD AUDIO to pick your file.'); try { $('file').click(); } catch (_) {} }
  } else if (state.playing) restart();
};
// Unlock audio on the tap itself (phones only allow starting audio from a direct tap), then the label opens the picker.
$('loadBtn').addEventListener('click', () => { ensureAudio().catch(() => {}); });
$('file').onchange = (e) => {
  const f = e.target.files && e.target.files[0];
  if (f) loadFile(f);
  e.target.value = '';   // picking the same file again still triggers a load
};
document.addEventListener('dragover', (e) => e.preventDefault());
document.addEventListener('drop', (e) => { e.preventDefault(); const f = e.dataTransfer.files[0]; if (f) loadFile(f); });
function setStatus(t) { $('status').textContent = t; }

// ---------------------------------------------------------------- audio
async function makeNode(ctx, extra = {}) {
  await ctx.audioWorklet.addModule(new URL('worklet.js?v=189b455', import.meta.url));
  return new AudioWorkletNode(ctx, 'epsilon-candy', {
    numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
    processorOptions: { wasm: (await loadWasm()).slice(0), params: { ...state.params }, ...extra },
  });
}

async function ensureAudio() {
  if (state.ctx) { if (state.ctx.state !== 'running') await state.ctx.resume(); return; }
  const ctx = new AudioContext({ latencyHint: 'interactive' });
  state.ctx = ctx;
  state.node = await makeNode(ctx);
  state.analyser = ctx.createAnalyser(); state.analyser.fftSize = 2048;
  state.node.connect(state.analyser).connect(ctx.destination);
  state.node.port.onmessage = (e) => { state.status = e.data.s; state.ppq = e.data.ppq; };
  window.__candyLab = state;   // for the automated browser test
  window.__candyFire = fire;
  setStatus(`Engine running at ${ctx.sampleRate} Hz · zero latency`);
}

function sourceBuffer(ctx) {
  const kind = $('source').value, bpm = Number($('bpmIn').value);
  if (kind === 'file' && state.fileBuf) return state.fileBuf;
  return makeDemo(ctx, kind === 'file' || kind === 'mic' ? 'beat' : kind, bpm);
}

async function play() {
  await ensureAudio();
  const bpm = Number($('bpmIn').value);
  if ($('source').value === 'mic') {
    try {
      state.mic = state.mic || await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    } catch (err) { setStatus('Microphone not available: ' + err.message); return; }
    state.src = state.ctx.createMediaStreamSource(state.mic);
    state.src.connect(state.node);
    state.node.port.postMessage({ transport: { playing: true, ppq: 0, bpm } });
    setStatus('Live input · clock runs at the BPM above · use headphones to avoid feedback');
  } else {
    const s = state.ctx.createBufferSource();
    s.buffer = sourceBuffer(state.ctx); s.loop = true;
    s.connect(state.node);
    s.start(state.ctx.currentTime + 0.05);
    state.src = s;
    setTimeout(() => state.node.port.postMessage({ transport: { playing: true, ppq: 0, bpm } }), 50);
  }
  state.playing = true; $('play').textContent = 'STOP';
}
function stop() {
  if (state.src) { try { state.src.stop?.(); } catch (_) {} state.src.disconnect(); state.src = null; }
  state.node?.port.postMessage({ transport: { playing: false } });
  state.playing = false; $('play').textContent = 'PLAY';
}
function restart() { stop(); play(); }

async function loadFile(file) {
  setStatus(`Loading ${file.name}…`);
  await ensureAudio();
  try {
    const bytes = await file.arrayBuffer();
    state.fileBuf = await new Promise((ok, fail) => {
      const p = state.ctx.decodeAudioData(bytes, ok, fail);   // callback form for older Safari
      if (p && p.then) p.then(ok, fail);
    });
    $('source').value = 'file';
    setStatus(`${file.name} · ${state.fileBuf.duration.toFixed(1)} s · set the BPM to match your loop`);
    if (state.playing) restart(); else play();
  } catch (err) {
    setStatus(`Could not read ${file.name}${err && err.message ? ' (' + err.message + ')' : ''}. Try WAV or MP3.`);
  }
}

// Offline render: the same worklet in an OfflineAudioContext, 8 bars from bar 1; LOCK makes it repeatable.
async function render() {
  await ensureAudio();
  const bpm = Number($('bpmIn').value), sr = state.ctx.sampleRate;
  const seconds = 8 * 4 * 60 / bpm + 2;
  const off = new OfflineAudioContext(2, Math.ceil(seconds * sr), sr);
  const node = await makeNode(off, { transport: { playing: true, ppq: 0, bpm } });
  const s = off.createBufferSource();
  s.buffer = sourceBuffer(off); s.loop = true; s.connect(node); node.connect(off.destination); s.start(0);
  setStatus('Rendering 8 bars…');
  const out = await off.startRendering();
  const url = URL.createObjectURL(new Blob([wav(out)], { type: 'audio/wav' }));
  const a = document.createElement('a');
  a.href = url; a.download = `Epsilon Candy ${$('preset').selectedOptions[0]?.text || ''} ${bpm}bpm.wav`; a.click();
  setStatus('Rendered 8 bars to WAV' + (state.params.lock ? ' (LOCK on: playback from bar 1 gives the same candy)' : ''));
  window.__candyLastRender = out;
}

function wav(buf) {
  const n = buf.length, ch = buf.numberOfChannels, b = new ArrayBuffer(44 + n * ch * 2), v = new DataView(b);
  const w = (o, s) => [...s].forEach((c, i) => v.setUint8(o + i, c.charCodeAt(0)));
  w(0, 'RIFF'); v.setUint32(4, 36 + n * ch * 2, true); w(8, 'WAVEfmt '); v.setUint32(16, 16, true); v.setUint16(20, 1, true);
  v.setUint16(22, ch, true); v.setUint32(24, buf.sampleRate, true); v.setUint32(28, buf.sampleRate * ch * 2, true);
  v.setUint16(32, ch * 2, true); v.setUint16(34, 16, true); w(36, 'data'); v.setUint32(40, n * ch * 2, true);
  const data = [...Array(ch).keys()].map((c) => buf.getChannelData(c));
  let o = 44;
  for (let i = 0; i < n; i++) for (let c = 0; c < ch; c++) { v.setInt16(o, Math.max(-1, Math.min(1, data[c][i])) * 32767, true); o += 2; }
  return b;
}

// ---------------------------------------------------------------- the Candy Wheel
const wheel = $('wheel'), wg = wheel.getContext('2d');
const W = wheel.width, H = wheel.height, C = { x: W / 2, y: H / 2 };
const D = Math.min(W, H), R_OUT = D * 0.455, R_IN = D * 0.285, R_CLOCK = R_IN - 32, FIRE_R = R_IN * 0.39, FIRE_Y = C.y + R_IN * 0.2;
const SPAN = Math.PI * 2 / 16;
const pol = (r, a) => ({ x: C.x + r * Math.sin(a), y: C.y - r * Math.cos(a) });
const font = (px, bold = true) => `${bold ? 700 : 400} ${px}px "Epsilon Dial", system-ui`;

function slotPath(slot, grow = 0) {
  const g = 0.022, a0 = slot * SPAN + g / 2, a1 = (slot + 1) * SPAN - g / 2;
  const p = new Path2D();
  p.arc(C.x, C.y, R_OUT + grow, a0 - Math.PI / 2, a1 - Math.PI / 2);
  p.arc(C.x, C.y, R_IN - grow, a1 - Math.PI / 2, a0 - Math.PI / 2, true);
  p.closePath();
  return p;
}
function shade(hex, k) {
  const n = parseInt(hex.slice(1), 16); let r = n >> 16, g = (n >> 8) & 255, b = n & 255;
  const f = (c) => Math.max(0, Math.min(255, Math.round(k >= 0 ? c + (255 - c) * k : c * (1 + k))));
  return `rgb(${f(r)},${f(g)},${f(b)})`;
}
function slotLabel(slot, text, color) {
  const am = slot * SPAN + SPAN / 2, rm = (R_IN + R_OUT) / 2, p = pol(rm, am), maxW = (R_OUT - R_IN) * 0.9;
  let px = 25; wg.font = font(px);
  while (wg.measureText(text).width > maxW && px > 14) { px -= 1; wg.font = font(px); }
  wg.save(); wg.translate(p.x, p.y);
  wg.rotate(am - Math.PI / 2 + (Math.sin(am) < 0 ? Math.PI : 0));
  wg.fillStyle = color; wg.textAlign = 'center'; wg.textBaseline = 'middle'; wg.fillText(text, 0, 1);
  wg.restore();
}
function curved(text, r, mid, color) {
  const bottom = Math.cos(mid) < -0.05, dir = bottom ? -1 : 1;
  wg.font = font(20); wg.fillStyle = color; wg.textAlign = 'center'; wg.textBaseline = 'middle';
  const ws = [...text].map((c) => wg.measureText(c).width + 1.5), total = ws.reduce((a, b) => a + b, 0);
  let a = mid - dir * total / r / 2;
  [...text].forEach((ch, i) => {
    const ac = a + dir * ws[i] / r / 2, p = pol(r, ac);
    wg.save(); wg.translate(p.x, p.y); wg.rotate(bottom ? ac + Math.PI : ac); wg.fillText(ch, 0, 0); wg.restore();
    a += dir * ws[i] / r;
  });
}

function drawWheel() {
  if (!state.info) return;
  const s = state.status || [0, 0.75, -1, 0, -1, 0, 0, 0, 0, 0, 0, -1, -1, 0];
  const [pos, win, active, prog, last, reason] = s, queued = s[11];
  const order = state.info.wheel, moves = state.info.moves;
  wg.clearRect(0, 0, W, H);
  wg.fillStyle = 'rgba(0,0,0,.35)'; wg.beginPath(); wg.arc(C.x, C.y + 12, R_OUT + 20, 0, Math.PI * 2); wg.fill();
  wg.fillStyle = '#150f1b'; wg.strokeStyle = '#3a2d45'; wg.lineWidth = 2;
  wg.beginPath(); wg.arc(C.x, C.y, R_OUT + 12, 0, Math.PI * 2); wg.fill(); wg.stroke();

  order.forEach((fx, slot) => {
    const hue = FAMILY[moves[fx].family], on = state.enabled.has(fx), isActive = fx === active;
    const path = slotPath(slot, isActive ? 6 : 0);
    if (on || isActive) {
      const am = slot * SPAN + SPAN / 2, po = pol(R_OUT, am), pi = pol(R_IN, am);
      const g = wg.createLinearGradient(po.x, po.y, pi.x, pi.y);
      g.addColorStop(0, shade(hue, isActive ? 0.45 : 0.15)); g.addColorStop(1, shade(hue, isActive ? 0.1 : -0.55));
      if (isActive) { wg.save(); wg.shadowColor = hue; wg.shadowBlur = 40; wg.fillStyle = g; wg.fill(path); wg.restore(); }
      wg.fillStyle = g; wg.fill(path);
      wg.strokeStyle = 'rgba(255,255,255,.28)'; wg.lineWidth = 4;
      wg.beginPath(); wg.arc(C.x, C.y, R_OUT - 4, slot * SPAN + 0.03 - Math.PI / 2, (slot + 1) * SPAN - 0.03 - Math.PI / 2); wg.stroke();
      if (isActive) { wg.strokeStyle = '#fff'; wg.lineWidth = 3; wg.stroke(path); }
    } else {
      wg.fillStyle = hue + '1a'; wg.fill(path); wg.strokeStyle = hue + '48'; wg.lineWidth = 2; wg.stroke(path);
    }
    if (fx === queued) { wg.setLineDash([8, 8]); wg.strokeStyle = shade(hue, 0.3); wg.lineWidth = 4; wg.stroke(slotPath(slot, 4)); wg.setLineDash([]); }
    if (slot === state.hover) { wg.strokeStyle = 'rgba(255,255,255,.5)'; wg.lineWidth = 3; wg.stroke(path); }
    if (fx === state.selected) { wg.strokeStyle = 'rgba(255,255,255,.95)'; wg.lineWidth = 5; wg.stroke(slotPath(slot, 4)); }
    slotLabel(slot, moves[fx].name, on || isActive ? 'rgba(26,15,29,.92)' : hue + '8c');
    if (isActive) {
      wg.strokeStyle = '#fff'; wg.lineWidth = 6; wg.lineCap = 'round';
      const a0 = slot * SPAN + 0.02 - Math.PI / 2;
      wg.beginPath(); wg.arc(C.x, C.y, R_OUT + 18, a0, a0 + (SPAN - 0.04) * Math.min(1, prog)); wg.stroke(); wg.lineCap = 'butt';
    }
  });
  FAMILY_NAME.forEach((n, f) => curved(n, R_OUT + 30, (f * 4 + 2) * SPAN, FAMILY[f]));

  // inner disc + turnaround clock
  wg.fillStyle = '#110c16'; wg.beginPath(); wg.arc(C.x, C.y, R_IN - 10, 0, Math.PI * 2); wg.fill();
  wg.strokeStyle = '#261c2f'; wg.lineWidth = 12; wg.beginPath(); wg.arc(C.x, C.y, R_CLOCK, 0, Math.PI * 2); wg.stroke();
  const every = Number($('every').value), beats = every * 4;
  for (let i = 0; i < beats; i++) {
    const bar = i % 4 === 0, a = i / beats * Math.PI * 2, p0 = pol(R_CLOCK - (bar ? 16 : 10), a), p1 = pol(R_CLOCK + (bar ? 16 : 8), a);
    wg.strokeStyle = bar ? 'rgba(248,241,249,.8)' : 'rgba(182,168,191,.4)'; wg.lineWidth = bar ? 3 : 2;
    wg.beginPath(); wg.moveTo(p0.x, p0.y); wg.lineTo(p1.x, p1.y); wg.stroke();
  }
  wg.strokeStyle = active >= 0 ? '#ff6fae' : 'rgba(255,111,174,.6)'; wg.lineWidth = 12;
  wg.beginPath(); wg.arc(C.x, C.y, R_CLOCK, win * Math.PI * 2 - Math.PI / 2, Math.PI * 1.5); wg.stroke();
  const tip = pol(R_CLOCK, pos * Math.PI * 2);
  wg.fillStyle = '#fff'; wg.beginPath(); wg.arc(tip.x, tip.y, 12, 0, Math.PI * 2); wg.fill();
  wg.strokeStyle = '#ff6fae'; wg.lineWidth = 3; wg.stroke();

  // readout
  wg.textAlign = 'center'; wg.textBaseline = 'middle';
  wg.font = font(34);
  wg.fillStyle = active >= 0 ? shade(FAMILY[moves[active].family], 0.2) : '#b6a8bf';
  wg.fillText(active >= 0 ? moves[active].name : last >= 0 ? moves[last].name : 'READY', C.x, C.y - R_IN * 0.5);
  wg.font = font(19); wg.fillStyle = '#b6a8bf';
  wg.fillText(active >= 0 ? (REASONS[reason] || '') + (queued >= 0 ? '  +  ' + moves[queued].name : '') : `${every} BAR CYCLE · ${$('bpmIn').value} BPM`,
              C.x, C.y - R_IN * 0.5 + 40);

  // FIRE
  const fr = FIRE_R * (1 - 0.04 * state.firePulse);
  if (state.firePulse > 0) { wg.strokeStyle = `rgba(255,111,174,${0.5 * state.firePulse})`; wg.lineWidth = 6; wg.beginPath(); wg.arc(C.x, FIRE_Y, FIRE_R + 14 * (1 - state.firePulse), 0, Math.PI * 2); wg.stroke(); }
  const fg = wg.createLinearGradient(C.x, FIRE_Y - fr, C.x, FIRE_Y + fr);
  fg.addColorStop(0, '#ff8cc0'); fg.addColorStop(1, '#c22a73');
  wg.fillStyle = fg; wg.beginPath(); wg.arc(C.x, FIRE_Y, fr, 0, Math.PI * 2); wg.fill();
  const gl = wg.createLinearGradient(C.x, FIRE_Y - fr, C.x, FIRE_Y);
  gl.addColorStop(0, 'rgba(255,255,255,.45)'); gl.addColorStop(1, 'rgba(255,255,255,0)');
  wg.fillStyle = gl; wg.beginPath(); wg.ellipse(C.x, FIRE_Y - fr * 0.45, fr * 0.72, fr * 0.48, 0, 0, Math.PI * 2); wg.fill();
  wg.fillStyle = '#fff'; wg.font = font(Math.round(fr * 0.45)); wg.fillText('FIRE', C.x, FIRE_Y + 3);

  // sprinkles burst
  if (state.sparkle > 0.01) {
    for (let i = 0; i < 10; i++) {
      const a = i / 10 * Math.PI * 2 + state.lastSpr, p = pol(R_CLOCK + 22 + 22 * (1 - state.sparkle), a);
      wg.fillStyle = FAMILY[i % 4]; wg.globalAlpha = state.sparkle;
      wg.beginPath(); wg.arc(p.x, p.y, 7 * state.sparkle, 0, Math.PI * 2); wg.fill();
    }
    wg.font = font(19); wg.fillStyle = '#ffbe5c'; wg.fillText('SPRINKLE: ' + SPRINKLES[state.lastSpr], C.x, C.y + R_IN * 0.74);
    wg.globalAlpha = 1;
  }
}

function canvasPoint(e) { const r = wheel.getBoundingClientRect(); return { x: (e.clientX - r.left) * W / r.width, y: (e.clientY - r.top) * H / r.height }; }
function slotAt(p) {
  const d = Math.hypot(p.x - C.x, p.y - C.y);
  if (d < R_IN || d > R_OUT) return -1;
  let a = Math.atan2(p.x - C.x, C.y - p.y); if (a < 0) a += Math.PI * 2;
  return Math.min(15, Math.floor(a / SPAN));
}
wheel.addEventListener('mousemove', (e) => { state.hover = slotAt(canvasPoint(e)); wheel.title = state.hover >= 0 ? state.info.moves[state.info.wheel[state.hover]].name + ' (click: edit, double-click: on/off, key ' + KEYS[state.hover] + ')' : ''; });
wheel.addEventListener('mouseleave', () => { state.hover = -1; });
wheel.addEventListener('click', (e) => {
  const p = canvasPoint(e);
  if (Math.hypot(p.x - C.x, p.y - FIRE_Y) < FIRE_R) return fire();
  const s = slotAt(p);
  if (s >= 0) selectMove(state.info.wheel[s]);
});
wheel.addEventListener('dblclick', (e) => {
  const s = slotAt(canvasPoint(e));
  if (s >= 0) { const fx = state.info.wheel[s]; setMove(fx, !state.enabled.has(fx)); }
});

// ---------------------------------------------------------------- play it from the computer keyboard
const typing = (e) => ['INPUT', 'SELECT', 'TEXTAREA'].includes(document.activeElement?.tagName) && document.activeElement.type !== 'range';
document.addEventListener('keydown', (e) => {
  if (!state.info || e.metaKey || e.ctrlKey || e.altKey || typing(e)) return;
  if (e.code === 'Space') { e.preventDefault(); if (!e.repeat) fire(); return; }
  const slot = KEYS.indexOf(e.key.toUpperCase());
  if (slot < 0 || e.repeat) return;
  const fx = state.info.wheel[slot];
  state.held.add(fx); selectMove(fx); playMove(fx);
});
document.addEventListener('keyup', (e) => {
  if (!state.info) return;
  const slot = KEYS.indexOf(e.key.toUpperCase());
  if (slot < 0) return;
  const fx = state.info.wheel[slot];
  if (state.held.delete(fx)) releaseMove(fx);
});
window.__candyPlay = playMove; window.__candyRelease = releaseMove;

// ---------------------------------------------------------------- scope + loop
const scope = $('scope'), sg = scope.getContext('2d');
let scopeData = null;
function drawScope() {
  const SW = scope.width, SH = scope.height;
  sg.fillStyle = '#0d0911'; sg.fillRect(0, 0, SW, SH);
  if (!state.analyser) return;
  scopeData = scopeData || new Uint8Array(state.analyser.frequencyBinCount);
  state.analyser.getByteFrequencyData(scopeData);
  const nyq = state.ctx.sampleRate / 2;
  const s = state.status, hue = s && s[2] >= 0 ? FAMILY[state.info.moves[s[2]].family] : '#ff6fae';
  sg.beginPath(); sg.moveTo(0, SH);
  for (let x = 0; x < SW; x++) {
    const f = 20 * Math.pow(nyq / 20, x / SW), bin = Math.min(scopeData.length - 1, Math.round(f / nyq * scopeData.length));
    sg.lineTo(x, SH - (scopeData[bin] / 255) * SH * 0.95);
  }
  sg.lineTo(SW, SH); sg.closePath();
  sg.fillStyle = hue + '40'; sg.fill(); sg.strokeStyle = hue; sg.lineWidth = 2; sg.stroke();
}

function logLine(html) {
  const line = document.createElement('div'); line.innerHTML = html; $('log').prepend(line);
  while ($('log').childElementCount > 80) $('log').lastChild.remove();
}

function tick() {
  const s = state.status;
  if (s && state.info) {
    const [, , active, , , reason, fired, busy, sparse, bright] = s, queued = s[11], spr = s[12], sprCount = s[13];
    [busy, sparse, bright].forEach((v, i) => { $('m' + i).style.width = Math.max(2, v * 100).toFixed(1) + '%'; });
    const bar = String(Math.floor(state.ppq / 4) + 1).padStart(3, ' ');
    if (fired > state.lastFired && active >= 0) {
      state.lastFired = fired;
      const m = state.info.moves[active];
      logLine(`bar ${bar} · <b style="color:${FAMILY[m.family]}">${m.name}</b>${queued >= 0 ? ` + <b style="color:${FAMILY[state.info.moves[queued].family]}">${state.info.moves[queued].name}</b>` : ''} · <span>${REASONS[reason] || ''}</span>`);
    }
    if (sprCount > state.lastSprinkles) {
      state.lastSprinkles = sprCount;
      if (spr >= 0) { state.sparkle = 1; state.lastSpr = spr; logLine(`bar ${bar} · <span>sprinkle</span> <b style="color:#ffbe5c">${SPRINKLES[spr]}</b>`); }
    }
  }
  state.sparkle = Math.max(0, state.sparkle - 0.05);
  state.firePulse = Math.max(0, state.firePulse - 0.06);
  drawWheel(); drawScope();
  requestAnimationFrame(tick);
}

// ---------------------------------------------------------------- start
loadInfo().then((info) => {
  state.info = info;
  info.presets.forEach((p, i) => { const o = document.createElement('option'); o.value = String(i); o.textContent = p.name; $('preset').appendChild(o); });
  $('preset').onchange = () => applyPreset(Number($('preset').value));
  $('prev').onclick = () => applyPreset((Number($('preset').value) + info.presets.length - 1) % info.presets.length);
  $('next').onclick = () => applyPreset((Number($('preset').value) + 1) % info.presets.length);
  applyPreset(0);
  requestAnimationFrame(tick);
}).catch((err) => setStatus('Could not load the engine: ' + err.message));
