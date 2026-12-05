// Epsilon Candy lab - UI and audio graph. The DSP is the plugin's C++ engine in candy.wasm.
import { makeDemo } from './demo.js';

const MOVES = ['STUTTER', 'REVERSE', 'TAPE STOP', 'THROW', 'SWEEP', 'CRUSH', 'FREEZE', 'RISE'];
const REASONS = ['', 'BUSY BAR', 'SPACE COMING', 'SUSTAINED', 'BY HAND', 'DICE'];
const KNOBS = [
  { id: 'density', name: 'Density', min: 0, max: 100, step: 1, value: 60, unit: ' %', send: (v) => v / 100 },
  { id: 'mix', name: 'Mix', min: 0, max: 100, step: 1, value: 100, unit: ' %', send: (v) => v / 100 },
  { id: 'tail', name: 'Tail', min: 0, max: 100, step: 1, value: 30, unit: ' %', send: (v) => v / 100 },
  { id: 'duck', name: 'Duck', min: 0, max: 100, step: 1, value: 50, unit: ' %', send: (v) => v / 100 },
  { id: 'output', name: 'Output', min: -18, max: 6, step: 0.1, value: 0, unit: ' dB', send: (v) => v },
  { id: 'variation', name: 'Variation', min: 1, max: 99, step: 1, value: 1, unit: '', send: (v) => v },
];

const $ = (id) => document.getElementById(id);
const state = { params: {}, ctx: null, node: null, src: null, analyser: null, playing: false, wasm: null, fileBuf: null, mic: null,
                status: null, lastFired: 0, ppq: 0 };

// ---------------------------------------------------------------- header wave (Brand Kit v3)
{
  let d = 'M0 4';
  for (let i = 1; i <= 48; i++) { const t = i / 48; d += ` L${(t * 114).toFixed(2)} ${(4 + Math.sin(t * Math.PI * 4) * 2.2 * (1 - t * 0.6)).toFixed(2)}`; }
  $('wave').setAttribute('d', d);
}

// ---------------------------------------------------------------- controls
function send(param, value) { state.params[param] = value; if (state.node) state.node.port.postMessage({ param, value }); }

const movesEl = $('moves');
MOVES.forEach((name, i) => {
  const b = document.createElement('button');
  b.className = 'toggle on'; b.innerHTML = `<span class="bar"></span>${name}`; b.id = 'move' + i;
  b.onclick = () => { b.classList.toggle('on'); send('move' + i, b.classList.contains('on')); };
  movesEl.appendChild(b);
  state.params['move' + i] = true;
});
const knobsEl = $('knobs');
for (const k of KNOBS) {
  const d = document.createElement('div'); d.className = 'knob';
  d.innerHTML = `<label>${k.name.toUpperCase()}<output id="${k.id}Out"></output></label><input id="${k.id}" type="range" min="${k.min}" max="${k.max}" step="${k.step}" value="${k.value}">`;
  knobsEl.appendChild(d);
  const input = d.querySelector('input'), out = d.querySelector('output');
  const upd = () => { const v = Number(input.value); out.textContent = (k.step < 1 ? v.toFixed(1) : v) + k.unit; send(k.id, k.send(v)); };
  input.oninput = upd; upd();
}
for (const id of ['smart', 'lock']) {
  $(id).onclick = () => { $(id).classList.toggle('on'); send(id, $(id).classList.contains('on')); };
  state.params[id] = true;
}
$('every').onchange = () => send('every', Number($('every').value));
$('length').onchange = () => send('length', Number($('length').value));
$('bpmIn').onchange = () => { send('bpm', Number($('bpmIn').value)); if (state.playing) restart(); };
send('every', 2); send('length', 1); send('bpm', 140);
$('fire').onclick = () => { ensureAudio().then(() => state.node.port.postMessage({ fire: true })); };
$('bypass').onclick = () => { $('bypass').classList.toggle('on'); if (state.node) state.node.port.postMessage({ bypass: $('bypass').classList.contains('on') }); };
$('play').onclick = () => (state.playing ? stop() : play());
$('render').onclick = render;
$('source').onchange = () => {
  if ($('source').value === 'file') $('file').click();
  else if (state.playing) restart();
};
$('file').onchange = (e) => e.target.files[0] && loadFile(e.target.files[0]);
document.addEventListener('dragover', (e) => e.preventDefault());
document.addEventListener('drop', (e) => { e.preventDefault(); const f = e.dataTransfer.files[0]; if (f) loadFile(f); });

function setStatus(t) { $('status').textContent = t; }

// ---------------------------------------------------------------- audio
async function loadWasm() {
  if (!state.wasm) {
    const r = await fetch(new URL('candy.wasm', import.meta.url));
    if (!r.ok) throw new Error('candy.wasm not found (' + r.status + ')');
    state.wasm = await r.arrayBuffer();
  }
  return state.wasm;
}

async function makeNode(ctx, extra = {}) {
  await ctx.audioWorklet.addModule(new URL('worklet.js', import.meta.url));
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
  setStatus(`Engine running at ${ctx.sampleRate} Hz · zero latency`);
}

function sourceBuffer() {
  const kind = $('source').value, bpm = Number($('bpmIn').value);
  if (kind === 'file' && state.fileBuf) return state.fileBuf;
  return makeDemo(state.ctx, kind === 'file' ? 'beat' : kind, bpm);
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
    const buf = sourceBuffer();
    const s = state.ctx.createBufferSource();
    s.buffer = buf; s.loop = true;
    s.connect(state.node);
    const when = state.ctx.currentTime + 0.05;
    s.start(when);
    state.src = s;
    // start the host transport on the same block the loop starts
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
  await ensureAudio();
  try {
    state.fileBuf = await state.ctx.decodeAudioData(await file.arrayBuffer());
    $('source').value = 'file';
    setStatus(`${file.name} · ${state.fileBuf.duration.toFixed(1)} s · set the BPM to match your loop`);
    if (state.playing) restart(); else play();
  } catch (err) { setStatus('Could not decode that file: ' + err.message); }
}

// Offline render: the same worklet in an OfflineAudioContext, 8 bars from bar 1, LOCK makes it repeatable.
async function render() {
  await ensureAudio();
  const bpm = Number($('bpmIn').value), sr = state.ctx.sampleRate;
  const seconds = 8 * 4 * 60 / bpm + 2;
  const off = new OfflineAudioContext(2, Math.ceil(seconds * sr), sr);
  const node = await makeNode(off, { transport: { playing: true, ppq: 0, bpm } });
  const s = off.createBufferSource();
  s.buffer = $('source').value === 'file' && state.fileBuf ? state.fileBuf : makeDemo(off, $('source').value === 'mic' ? 'beat' : $('source').value, bpm);
  s.loop = true; s.connect(node); node.connect(off.destination); s.start(0);
  setStatus('Rendering 8 bars…');
  const out = await off.startRendering();
  const url = URL.createObjectURL(new Blob([wav(out)], { type: 'audio/wav' }));
  const a = document.createElement('a');
  a.href = url; a.download = `Epsilon Candy render v${state.params.variation} ${bpm}bpm.wav`; a.click();
  setStatus('Rendered 8 bars to WAV' + (state.params.lock ? ' (LOCK on: playback from bar 1 gives the same moves)' : ''));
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

// ---------------------------------------------------------------- drawing
const ring = $('ring'), rg = ring.getContext('2d');
const scope = $('scope'), sg = scope.getContext('2d');
let scopeData = null;

function drawRing() {
  const s = state.status || [0, 0.75, -1, 0, -1, 0, 0, 0, 0, 0, 0];
  const [pos, win, active, prog, last, reason] = s;
  const W = ring.width, c = W / 2, R = W * 0.44, th = W * 0.03;
  const every = Number($('every').value), beats = every * 4;
  rg.clearRect(0, 0, W, W);
  rg.fillStyle = '#1f2125'; rg.strokeStyle = '#3b3f46'; rg.lineWidth = 2;
  rg.beginPath(); rg.arc(c, c, R + th * 1.6, 0, Math.PI * 2); rg.fill(); rg.stroke();
  const a0 = -Math.PI / 2;
  rg.lineWidth = th; rg.strokeStyle = '#292c31';
  rg.beginPath(); rg.arc(c, c, R, 0, Math.PI * 2); rg.stroke();
  rg.strokeStyle = active >= 0 ? '#e58fae' : 'rgba(229,143,174,.55)';
  rg.beginPath(); rg.arc(c, c, R, a0 + win * Math.PI * 2, a0 + Math.PI * 2); rg.stroke();
  for (let i = 0; i < beats; i++) {
    const bar = i % 4 === 0, a = a0 + (i / beats) * Math.PI * 2;
    const r0 = R - th * (bar ? 1.4 : 0.9), r1 = R + th * (bar ? 0.9 : 0.4);
    rg.strokeStyle = bar ? 'rgba(242,243,245,.8)' : 'rgba(162,167,175,.45)'; rg.lineWidth = bar ? 3 : 1.5;
    rg.beginPath(); rg.moveTo(c + r0 * Math.cos(a), c + r0 * Math.sin(a)); rg.lineTo(c + r1 * Math.cos(a), c + r1 * Math.sin(a)); rg.stroke();
  }
  const a = a0 + pos * Math.PI * 2;
  rg.strokeStyle = 'rgba(162,167,175,.5)'; rg.lineWidth = 2;
  rg.beginPath(); rg.moveTo(c + R * 0.4 * Math.cos(a), c + R * 0.4 * Math.sin(a)); rg.lineTo(c + (R - th * 1.2) * Math.cos(a), c + (R - th * 1.2) * Math.sin(a)); rg.stroke();
  rg.fillStyle = active >= 0 ? '#e4d3a3' : '#f2f3f5';
  rg.beginPath(); rg.arc(c + R * Math.cos(a), c + R * Math.sin(a), th * 0.55, 0, Math.PI * 2); rg.fill();
  rg.textAlign = 'center'; rg.textBaseline = 'middle';
  rg.font = `700 ${W * 0.06}px "Epsilon Dial", system-ui`;
  rg.fillStyle = active >= 0 ? '#e4d3a3' : '#a2a7af';
  rg.fillText(active >= 0 ? MOVES[active] : last >= 0 ? 'LAST: ' + MOVES[last] : 'WAITING', c, c - W * 0.03);
  if (active >= 0) { rg.font = `700 ${W * 0.032}px "Epsilon Dial", system-ui`; rg.fillStyle = '#e58fae'; rg.fillText(REASONS[reason] || '', c, c + W * 0.04); }
  rg.font = `700 ${W * 0.028}px "Epsilon Dial", system-ui`; rg.fillStyle = '#6b7077';
  rg.fillText(`${every} BAR CYCLE · ${Number($('bpmIn').value)} BPM`, c, c + W * 0.12);
}

function drawScope() {
  const W = scope.width, H = scope.height;
  sg.fillStyle = '#121316'; sg.fillRect(0, 0, W, H);
  if (!state.analyser) return;
  scopeData = scopeData || new Uint8Array(state.analyser.frequencyBinCount);
  state.analyser.getByteFrequencyData(scopeData);
  const nyq = state.ctx.sampleRate / 2;
  sg.beginPath(); sg.moveTo(0, H);
  for (let x = 0; x < W; x++) {
    const f = 20 * Math.pow(nyq / 20, x / W), bin = Math.min(scopeData.length - 1, Math.round(f / nyq * scopeData.length));
    sg.lineTo(x, H - (scopeData[bin] / 255) * H * 0.95);
  }
  sg.lineTo(W, H); sg.closePath();
  const active = state.status && state.status[2] >= 0;
  sg.fillStyle = active ? 'rgba(228,211,163,.35)' : 'rgba(229,143,174,.25)'; sg.fill();
  sg.strokeStyle = active ? '#e4d3a3' : '#e58fae'; sg.lineWidth = 2; sg.stroke();
}

function tick() {
  const s = state.status;
  if (s) {
    const [, , active, prog, , reason, fired, busy, sparse, bright] = s;
    MOVES.forEach((_, i) => {
      const b = $('move' + i);
      b.classList.toggle('firing', i === active);
      b.firstChild.style.width = i === active ? `calc(${(prog * 100).toFixed(1)}% - 16px)` : '0';
    });
    [busy, sparse, bright].forEach((v, i) => { $('m' + i).style.width = Math.max(2, v * 100).toFixed(1) + '%'; });
    if (fired > state.lastFired && active >= 0) {
      state.lastFired = fired;
      const bar = Math.floor(state.ppq / 4) + 1;
      const line = document.createElement('div');
      line.innerHTML = `bar ${String(bar).padStart(3, ' ')} · <b>${MOVES[active]}</b> · <span>${REASONS[reason] || ''}</span>`;
      $('log').prepend(line);
      while ($('log').childElementCount > 60) $('log').lastChild.remove();
    }
  }
  drawRing(); drawScope();
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
