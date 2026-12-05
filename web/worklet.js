// Epsilon Candy lab - AudioWorklet that runs the plugin's own C++ engine (candy.wasm).
// Transport (play position in beats) is kept here, sample-accurately, like a DAW host would.
const PARAM = { density: 0, every: 1, length: 2, mix: 3, tail: 4, duck: 5, output: 6, bpm: 7, smart: 8, lock: 9, variation: 10, sprinkles: 11, combo: 12 };

class EpsilonCandyProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = options.processorOptions || {};
    const mod = new WebAssembly.Module(o.wasm);
    const wasi = { fd_close: () => 0, fd_seek: () => 0, fd_write: () => 0 };
    this.ex = new WebAssembly.Instance(mod, { wasi_snapshot_preview1: wasi }).exports;
    this.ex._initialize();
    this.h = this.ex.candy_create(sampleRate);
    this.pL = this.ex.candy_left(this.h);
    this.pR = this.ex.candy_right(this.h);
    this.pS = this.ex.candy_status(this.h);
    this.views();
    this.playing = false; this.ppq = 0; this.bpm = 140; this.bpb = 4;
    this.bypass = false; this.statusEvery = Math.round(sampleRate / 40); this.sinceStatus = 0;
    for (const [k, v] of Object.entries(o.params || {})) this.set(k, v);
    if (o.transport) Object.assign(this, o.transport);
    this.port.onmessage = (e) => {
      const m = e.data;
      if (m.param) this.set(m.param, m.value);
      if (m.fire) this.ex.candy_fire(this.h);
      if (m.trigger !== undefined) this.ex.candy_trigger(this.h, m.trigger);
      if (m.release !== undefined) this.ex.candy_release(this.h, m.release);
      if (m.transport) Object.assign(this, m.transport);
      if (m.bypass !== undefined) this.bypass = m.bypass;
      if (m.reset) this.ex.candy_reset(this.h);
    };
  }
  views() {
    const buf = this.ex.memory.buffer;
    this.buf = buf;
    this.L = new Float32Array(buf, this.pL, 4096);
    this.R = new Float32Array(buf, this.pR, 4096);
    this.S = new Float32Array(buf, this.pS, 16);
  }
  set(key, value) {
    if (key.startsWith('move')) this.ex.candy_set(this.h, 20 + Number(key.slice(4)), value ? 1 : 0);
    else if (key.startsWith('amt')) this.ex.candy_set(this.h, 40 + Number(key.slice(3)), Number(value));
    else if (key in PARAM) this.ex.candy_set(this.h, PARAM[key], Number(value));
    if (key === 'bpm' && !this.playing) this.bpm = Number(value);
  }
  process(inputs, outputs) {
    if (this.ex.memory.buffer !== this.buf) this.views();
    const out = outputs[0], n = out[0].length;
    const inp = inputs[0] || [];
    const i0 = inp[0], i1 = inp[1] || inp[0];
    for (let i = 0; i < n; i++) { this.L[i] = i0 ? i0[i] : 0; this.R[i] = i1 ? i1[i] : 0; }
    this.ex.candy_process(this.h, n, this.playing ? 1 : 0, this.ppq, this.bpm, this.bpb);
    if (this.playing) this.ppq += n * this.bpm / (60 * sampleRate);
    const oL = out[0], oR = out[1] || out[0];
    if (this.bypass) {
      for (let i = 0; i < n; i++) { oL[i] = i0 ? i0[i] : 0; oR[i] = i1 ? i1[i] : 0; }
    } else {
      oL.set(this.L.subarray(0, n)); oR.set(this.R.subarray(0, n));
    }
    this.sinceStatus += n;
    if (this.sinceStatus >= this.statusEvery) {
      this.sinceStatus = 0;
      this.ex.candy_status(this.h);   // refreshes the status block
      this.port.postMessage({ s: Array.from(this.S.subarray(0, 14)), ppq: this.ppq });
    }
    return true;
  }
}
registerProcessor('epsilon-candy', EpsilonCandyProcessor);
