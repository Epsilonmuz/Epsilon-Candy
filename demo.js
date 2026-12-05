// Epsilon Candy lab - demo material synthesised in the browser (no samples to download).
// Every loop is exactly 4 bars at the given tempo so the turnaround lines up with the loop.

function rng(seed) { let s = seed >>> 0; return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296) * 2 - 1; }

function addKick(L, R, sr, at) {
  const n = Math.floor(sr * 0.45);
  for (let i = 0; i < n && at + i < L.length; i++) {
    const t = i / sr, f = 48 + 110 * Math.exp(-t * 28);
    const ph = 2 * Math.PI * (48 * t + (110 / 28) * (1 - Math.exp(-t * 28)));
    const v = 0.85 * Math.sin(ph) * Math.exp(-t * 7) + 0.25 * Math.exp(-t * 120) * Math.sin(2 * Math.PI * f * 3 * t);
    L[at + i] += v; R[at + i] += v;
  }
}
function addSnare(L, R, sr, at, r) {
  const n = Math.floor(sr * 0.25);
  let lp = 0;
  for (let i = 0; i < n && at + i < L.length; i++) {
    const t = i / sr, nz = r(); lp += 0.5 * (nz - lp);
    const v = 0.35 * (nz - lp) * Math.exp(-t * 18) + 0.3 * Math.sin(2 * Math.PI * 190 * t) * Math.exp(-t * 30);
    L[at + i] += v * 0.95; R[at + i] += v;
  }
}
function addHat(L, R, sr, at, r, open, pan) {
  const n = Math.floor(sr * (open ? 0.22 : 0.05));
  let p1 = 0, p2 = 0;
  for (let i = 0; i < n && at + i < L.length; i++) {
    const t = i / sr, nz = r();
    const hp = nz - p1; p1 = nz; const hp2 = hp - p2; p2 = hp;
    const v = 0.12 * hp2 * Math.exp(-t * (open ? 14 : 70));
    L[at + i] += v * (1 - pan); R[at + i] += v * (1 + pan);
  }
}
function addChord(L, R, sr, at, len, freqs, gain, pluck) {
  for (const [k, f] of freqs.entries()) {
    let lp = 0, ph = 0;
    const det = 1 + (k % 2 ? 0.003 : -0.003);
    for (let i = 0; i < len && at + i < L.length; i++) {
      const t = i / sr;
      ph += f * det / sr; ph -= Math.floor(ph);
      const saw = 2 * ph - 1;
      const cut = pluck ? 0.02 + 0.25 * Math.exp(-t * 9) : 0.06 + 0.03 * Math.sin(t * 1.3);
      lp += cut * (saw - lp);
      const env = pluck ? Math.exp(-t * 3.5) : Math.min(1, t * 6) * Math.min(1, (len - i) / (sr * 0.05));
      const v = gain * lp * env;
      L[at + i] += v * (k % 2 ? 0.8 : 1.0); R[at + i] += v * (k % 2 ? 1.0 : 0.8);
    }
  }
}
function addBass(L, R, sr, at, len, f) {
  let ph = 0;
  for (let i = 0; i < len && at + i < L.length; i++) {
    const t = i / sr; ph += f / sr;
    const v = 0.32 * Math.sin(2 * Math.PI * ph + 0.6 * Math.sin(2 * Math.PI * ph * 2)) * Math.min(1, t * 80) * Math.exp(-t * 1.5) * Math.min(1, (len - i) / 200);
    L[at + i] += v; R[at + i] += v;
  }
}

const N = (m) => 440 * Math.pow(2, (m - 69) / 12);
const PROG = [[57, 60, 64, 67], [53, 57, 60, 64], [48, 52, 55, 59], [55, 59, 62, 65]];   // Am7 Fmaj7 Cmaj7 G7

export function makeDemo(ctx, kind, bpm) {
  const sr = ctx.sampleRate, spb = 60 / bpm * sr, len = Math.round(spb * 16);
  const buf = ctx.createBuffer(2, len, sr);
  const L = buf.getChannelData(0), R = buf.getChannelData(1);
  const r = rng(7);
  const drums = kind !== 'pad', music = kind !== 'drums';
  for (let bar = 0; bar < 4; bar++) {
    const b0 = bar * 4 * spb;
    if (drums) {
      for (const k of [0, 1.5, 2.5, bar % 2 ? 3.25 : -1]) if (k >= 0) addKick(L, R, sr, Math.round(b0 + k * spb));
      for (const s of [1, 3]) addSnare(L, R, sr, Math.round(b0 + s * spb), r);
      for (let h = 0; h < 8; h++) addHat(L, R, sr, Math.round(b0 + h * spb / 2), r, h === 7 && bar === 3, h % 2 ? 0.3 : -0.3);
      if (bar === 1 || bar === 3) for (let h = 0; h < 4; h++) addHat(L, R, sr, Math.round(b0 + (3 + h / 4) * spb), r, false, 0);
    }
    if (music) {
      const ch = PROG[bar].map(N);
      if (kind === 'pad') addChord(L, R, sr, Math.round(b0), Math.round(4 * spb), ch, 0.09, false);
      else {
        for (const s of [0, 0.75, 1.5, 2.5]) addChord(L, R, sr, Math.round(b0 + s * spb), Math.round(spb * 0.7), ch, 0.08, true);
        addBass(L, R, sr, Math.round(b0), Math.round(spb * 1.4), N(PROG[bar][0] - 24));
        addBass(L, R, sr, Math.round(b0 + 2.5 * spb), Math.round(spb * 1.2), N(PROG[bar][0] - 24));
      }
    }
  }
  let peak = 0;
  for (let i = 0; i < len; i++) peak = Math.max(peak, Math.abs(L[i]), Math.abs(R[i]));
  const g = 0.7 / Math.max(peak, 1e-6);
  for (let i = 0; i < len; i++) { L[i] *= g; R[i] *= g; }
  return buf;
}
