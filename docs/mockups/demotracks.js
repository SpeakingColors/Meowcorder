// Meowcorder demo tracks: short arranged dance tracks made by code from generic melody grids of the Studio 87 music library
// (16th-note grids, scientific pitch, C4 = MIDI 60). Nothing is downloaded. Used by the mockup (File, Demo sounds) and tools/render_demos.js.
// Voices use polyBLEP saws (no aliasing); kick ducks the bass and leads; every track is 8 bars: intro, lead in, build, drop.
(function (root) {
'use strict';
const MC = root.MC || require('./engine.js');
const GRIDS = 
{"euphoric-hs-fsm": ["C#5 - E5 F#5 - E5 C#5 - B4 - C#5 - A4 - B4 C#5", "D5 - F#5 A5 - F#5 E5 - D5 - E5 - F#5 - G#5 A5", "C#6 - B5 A5 - G#5 A5 - E5 - F#5 - A5 - B5 C#6", "B5 - - G#5 - E5 - F#5 - G#5 A5 G#5 F#5 E5 D5 C#5"], "screech-f-phrygian": [". . F2 - . . F2 Gb2 . . F2 - . C3 - Db3", ". . F2 - . . Ab2 Gb2 . . F2 - Eb2 F2 Gb2 F2"], "trance-anthem-fsm": ["C#5 - - A4 - B4 - C#5 - - E5 - C#5 - B4 A4", "D5 - - A4 - B4 - D5 - - F#5 - E5 - D5 -", "E5 - - C#5 - D5 - E5 - - A5 - G#5 - F#5 E5", "G#5 - - E5 - F#5 - G#5 - - E5 - B4 - C#5 D5"], "octave-bounce-bass-fsm": [". F#1 F#2 F#1 . F#1 C#2 F#2 . F#1 F#2 F#1 . E2 F#2 A2", ". D1 D2 D1 . D1 A1 D2 . D1 D2 D1 . C#2 D2 E2", ". A1 A2 A1 . A1 E2 A2 . A1 A2 A1 . G#2 A2 B2", ". E1 E2 E1 . E1 B1 E2 . E1 E2 B1 E1 G#1 B1 E2"], "gate-arp-dm": ["D4 A4 F4 D5 A4 F4 E5 A4 F4 D5 A4 F4 C5 A4 D5 A4", "Bb3 F4 D4 D5 F4 D4 C5 F4 D4 Bb4 F4 D4 A4 F4 Bb4 F4", "C4 G4 E4 E5 G4 E4 D5 G4 E4 C5 G4 E4 B4 G4 C5 G4", "A3 E4 C4 C5 E4 C4 B4 E4 C4 A4 E4 C4 G4 A4 B4 C5"], "happy-hardcore-singalong-am-170": ["E5 - C5 A4 - C5 D5 E5 - G5 - E5 - D5 C5 A4", "D5 - B4 G4 - B4 C5 D5 - G5 - F5 - E5 D5 B4", "C5 - A4 E4 - A4 B4 C5 - E5 - A5 - G5 E5 C5", "B4 B5 . G5 G4 . E5 E4 . D5 E5 G5 A5 G5 E5 D5"], "happy-kit-lead-fsm": ["C#5 . E5 F#5 . E5 . C#5 . B4 A4 . B4 . C#5 E5", "F#5 . E5 F#5 . A5 . F#5 . E5 C#5 . B4 . C#5 E5", "A5 - . G#5 A5 B5 . A5 . F#5 E5 . C#5 E5 F#5 A5", "B5 B4 . G#5 G#4 . E5 E4 . F#5 G#5 A5 B5 A5 G#5 E5"], "offbeat-bass-hc-fsm": [". . F#1 - . . F#1 - . . F#1 - . . F#2 E2", ". . D1 - . . D1 - . . D1 - . . D2 C#2", ". . A1 - . . A1 - . . A1 - . . A2 G#2", ". . E1 - . . E1 - . . E1 F#1 G#1 A1 B1 C#2"], "dnb-reese-fm": ["F1 - - Ab1 - - Bb1 - C2 - F1 - Eb1 - Db1 -"], "dnb-anthem-lead-fm": ["C5 - - G5 - - Ab5 - G5 - Eb5 - F5 - C5 D5"], "stadium-anthem-kit-d-bass": [". G1 - G2 . G1 D2 - . G1 - G2 . D2 G2 A2", ". A1 - A2 . A1 E2 - . A1 - A2 . E2 A2 B2", ". B1 - B2 . B1 F#2 - . B1 - B2 . F#2 A2 B2", ". F#1 - F#2 . F#1 C#2 - . F#1 A1 C#2 E2 D2 C#2 A1"], "stadium-anthem-kit-d-lead": ["F#5 - . D5 - . B4 - D5 - . F#5 - . A5 F#5", "E5 - . C#5 - . A4 - C#5 - . E5 - . F#5 E5", "D5 - . B4 - . F#4 - B4 - . D5 - . F#5 A5", "E5 - . C#5 - . A4 - B4 - C#5 - D5 - E5 F#5"], "acid-f-phrygian-132": ["F2 F3 F2 Gb2 C3 . F2 Ab2 F3 Eb3 C3 Gb2 F2 F3 Eb3 C3"], "acid-hard-fsharp-phrygian-148": ["F#2 F#3 G2 F#2 C#3 . F#2 D3 C#3 B2 A2 G2 F#2 F#3 E3 C#3", "F#2 F#3 G2 F#2 E3 . D3 C#3 F#3 G3 F#3 E3 D3 C#3 B2 G2"], "melodic-techno-dm-sub": [". D1 D1 D1 . D1 D1 D1 . D1 D1 D1 . F1 E1 C1"], "melodic-techno-dm-arp": ["D4 F4 A4 D4 F4 A4 D4 F4 A4 D5 A4 F4 E4 F4 A4 C5", "Bb3 D4 G4 Bb3 D4 G4 Bb3 D4 G4 Bb4 G4 D4 C4 D4 F4 A4"]};
const NOTE = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
function parseGrid(bars) { // -> [{step, len, midi}] over bars.length*16 steps
  const ev = []; let cur = null, step = 0;
  for (const bar of bars) for (const tok of bar.trim().split(/\s+/)) {
    if (tok === '.') { cur = null; }
    else if (tok === '-') { if (cur) cur.len++; }
    else { const m = /^([A-G])(#|b)?(-?\d)$/.exec(tok); if (!m) { cur = null; } else { cur = { step, len: 1, midi: 12 * (+m[3] + 1) + NOTE[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0) }; ev.push(cur); } }
    step++;
  }
  return { ev, steps: step };
}
const mtof = m => 440 * Math.pow(2, (m - 69) / 12);
function blep(p, dt) { if (p < dt) { p /= dt; return p + p - p * p - 1; } if (p > 1 - dt) { p = (p - 1) / dt; return p * p + p + p + 1; } return 0; }
function rngMk(s) { let x = s >>> 0; return () => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x / 4294967296; }; }

// voices: add one note into stereo buffers (l, r) from sample i0, n samples held, release rel samples
const VOICES = {
  super(l, r, i0, n, rel, f, g, sr, o) { // 5 detuned saws spread left to right, two one-pole low passes per side, soft attack
    const det = [-.2, -.09, 0, .1, .21].map(x => x * (o.det || 1)), pan = [-.7, -.3, 0, .3, .7], ph = det.map((_, k) => (k * .21) % 1), cut = 1 - Math.exp(-2 * Math.PI * (o.cut || 5200) / sr);
    let a1 = 0, a2 = 0, b1 = 0, b2 = 0; const tot = n + rel;
    for (let i = 0; i < tot && i0 + i < l.length; ++i) {
      const e = Math.min(1, i / (o.att || 160)) * (i < n ? 1 : Math.exp(-(i - n) / (rel / 4.5)));
      let a = 0, b = 0;
      for (let k = 0; k < 5; ++k) { const dt = f * Math.pow(2, det[k] / 12 * .5) / sr; ph[k] += dt; if (ph[k] >= 1) ph[k] -= 1; const v = 2 * ph[k] - 1 - blep(ph[k], dt); a += v * (.55 - pan[k] * .45); b += v * (.55 + pan[k] * .45); }
      a1 += (a - a1) * cut; a2 += (a1 - a2) * cut; b1 += (b - b1) * cut; b2 += (b1 - b2) * cut;
      l[i0 + i] += a2 * e * g * .3; r[i0 + i] += b2 * e * g * .3;
    }
  },
  bass(l, r, i0, n, rel, f, g, sr, o) { // saw + sine sub, low pass, short release
    let p = 0, q = 0, s = 0; const dt = f / sr, cut = 1 - Math.exp(-2 * Math.PI * (o.cut || 700) / sr), tot = n + rel;
    for (let i = 0; i < tot && i0 + i < l.length; ++i) {
      p += dt; if (p >= 1) p -= 1; q += dt * .5; if (q >= 1) q -= 1;
      const saw = 2 * p - 1 - blep(p, dt); s += (saw - s) * cut; const e = Math.min(1, i / 60) * (i < n ? 1 : Math.exp(-(i - n) / (rel / 5)));
      const y = (s * .7 + Math.sin(2 * Math.PI * q) * .8) * e * g * .5; l[i0 + i] += y; r[i0 + i] += y;
    }
  },
  acid(l, r, i0, n, rel, f, g, sr, o) { // saw into a resonant low pass (state variable), decaying cutoff
    let p = 0, lo = 0, bp = 0; const dt = f / sr, tot = n + rel, q = o.res || .18;
    for (let i = 0; i < tot && i0 + i < l.length; ++i) {
      p += dt; if (p >= 1) p -= 1; const x = 2 * p - 1 - blep(p, dt), fc = (o.cut || 380) + (o.env || 2600) * Math.exp(-i / (.09 * sr)), F = 2 * Math.sin(Math.PI * Math.min(.2, fc / sr));
      lo += F * bp; const hi = x - lo - q * bp; bp += F * hi; const e = Math.min(1, i / 40) * (i < n ? 1 : Math.exp(-(i - n) / (rel / 5)));
      const y = Math.tanh(lo * 1.6) * e * g * .45; l[i0 + i] += y; r[i0 + i] += y;
    }
  },
  pluck(l, r, i0, n, rel, f, g, sr, o) { // two saws, low pass that closes fast: classic trance pluck
    let p = [0, .37], s = 0; const dt = f / sr, tot = n + rel;
    for (let i = 0; i < tot && i0 + i < l.length; ++i) {
      let x = 0; for (let k = 0; k < 2; ++k) { const d = dt * (k ? 1.004 : .997); p[k] += d; if (p[k] >= 1) p[k] -= 1; x += 2 * p[k] - 1 - blep(p[k], d); }
      const fc = 500 + 5500 * Math.exp(-i / (.12 * sr)), c = 1 - Math.exp(-2 * Math.PI * fc / sr); s += (x - s) * c;
      const e = Math.min(1, i / 30) * Math.exp(-i / (.32 * sr)) * (i < n ? 1 : Math.exp(-(i - n) / (rel / 5))); const y = s * e * g * .4, pn = ((i0 + i) / 997 % 1 - .5) * .0; l[i0 + i] += y; r[i0 + i] += y;
    }
  }
};
// drums
function kickAt(l, r, i0, sr, hard, g) {
  const L = Math.floor((hard ? .42 : .3) * sr); let ph = 0;
  for (let i = 0; i < L && i0 + i < l.length; ++i) {
    const t = i / sr, fr = (hard ? 52 : 46) + (hard ? 420 : 170) * Math.exp(-t * (hard ? 22 : 30)); ph += 2 * Math.PI * fr / sr;
    let y = Math.sin(ph) * Math.exp(-t * (hard ? 5.5 : 9)); if (hard) y = Math.tanh(y * 3.2) * .85; else y *= 1;
    if (i < 90) y += (i % 2 ? -1 : 1) * .25 * Math.exp(-i / 18); y *= Math.min(1, i / 8) * g; l[i0 + i] += y; r[i0 + i] += y;
  }
}
function noiseHit(l, r, i0, sr, len, hp, g, decay, rnd, pan) { // high passed noise: hats, claps
  let lp = 0, hpS = 0; const L = Math.floor(len * sr), c = 1 - Math.exp(-2 * Math.PI * hp / sr);
  for (let i = 0; i < L && i0 + i < l.length; ++i) { const n = rnd() * 2 - 1; lp += (n - lp) * c; const h = n - lp, e = Math.exp(-i / (decay * sr)) * Math.min(1, i / 12), y = h * e * g; l[i0 + i] += y * (1 - pan); r[i0 + i] += y * (1 + pan); }
}
function clapAt(l, r, i0, sr, g, rnd) { for (const d of [0, .011, .022]) noiseHit(l, r, i0 + Math.floor(d * sr), sr, .02, 1100, g * .5, .006, rnd, 0); noiseHit(l, r, i0 + Math.floor(.03 * sr), sr, .2, 900, g * .55, .06, rnd, 0); }
function snareAt(l, r, i0, sr, g, rnd) { noiseHit(l, r, i0, sr, .2, 1800, g, .05, rnd, 0); let ph = 0; for (let i = 0; i < .12 * sr && i0 + i < l.length; ++i) { ph += 2 * Math.PI * (190 + 90 * Math.exp(-i / (.02 * sr))) / sr; const y = Math.sin(ph) * Math.exp(-i / (.035 * sr)) * g * .6; l[i0 + i] += y; r[i0 + i] += y; } }

// spec: { bpm, name, hard, kick:'four'|'dnb', clap:true, hatOpen:true, hat16:true, bass:{grid,voice,gain,opt,octave}, lead:{...}, lead2:{...} }
function renderTrack(spec, sr) {
  const bars = 8, spb = 60 / spec.bpm * 4, step = spb / 16, len = Math.floor((bars * spb + .9) * sr), rnd = rngMk(spec.seed || 9);
  const L = new Float32Array(len), R = new Float32Array(len), bl = new Float32Array(len), br = new Float32Array(len), ll = new Float32Array(len), lr = new Float32Array(len);
  const S = k => Math.floor(k * step * sr), kicks = [];
  const place = (cfg, from, to, bufL, bufR) => { // lay a grid over bars [from, to)
    const gr = parseGrid(GRIDS[cfg.grid]), total = gr.steps;
    for (let st0 = from * 16; st0 < to * 16; st0 += total) for (const e of gr.ev) {
      const st = st0 + e.step; if (st >= to * 16) continue; const nl = Math.min(e.len, to * 16 - st), n = Math.max(40, Math.floor(nl * step * sr * (cfg.gate || .96))), rel = Math.floor((cfg.rel || .09) * sr);
      VOICES[cfg.voice](bufL, bufR, S(st), n, rel, mtof(e.midi + 12 * (cfg.oct || 0)), cfg.gain, sr, cfg.opt || {});
    }
  };
  // arrangement: bars 0-1 drums and bass, 2-5 lead, 6 build (kick out on the last beat), 7 drop with lead2
  place(spec.bass, 0, bars, bl, br);
  place(spec.lead, 2, 7, ll, lr);
  if (spec.lead2) place(spec.lead2, 4, 7, ll, lr);
  place(spec.lead, 7, 8, ll, lr); if (spec.lead2) place(spec.lead2, 7, 8, ll, lr);
  // drums
  const ks = spec.kick === 'dnb' ? [0, 10] : [0, 4, 8, 12];
  for (let b = 0; b < bars; ++b) {
    for (const k of ks) { if (b === 6 && k >= 12 && spec.kick !== 'dnb') continue; const i0 = S(b * 16 + k); kicks.push(i0); kickAt(L, R, i0, sr, spec.hard, 1); }
    if (spec.kick === 'dnb') for (const k of [4, 12]) snareAt(L, R, S(b * 16 + k), sr, .7, rnd);
    else if (spec.clap && b >= 1) for (const k of [4, 12]) clapAt(L, R, S(b * 16 + k), sr, .6, rnd);
    if (spec.hatOpen !== false) for (const k of [2, 6, 10, 14]) if (!(b === 6 && k === 14)) noiseHit(L, R, S(b * 16 + k), sr, .12, 7000, .22, .045, rnd, .12);
    if (spec.hat16 || spec.kick === 'dnb') for (let k = 0; k < 16; ++k) if (spec.kick === 'dnb' ? k % 2 === 0 || k % 4 === 3 : k % 2 === 1) noiseHit(L, R, S(b * 16 + k), sr, .035, 8000, .09 + (k % 4 === 2 ? .04 : 0), .01, rnd, -.15);
  }
  // snare roll and riser in bar 6
  for (let k = 0; k < 16; ++k) { const g = .25 + .5 * k / 16; if (k >= 8 && (k % 2 === 0 || k >= 12)) snareAt(L, R, S(6 * 16 + k), sr, g, rnd); }
  { let lp = 0; const a0 = S(5 * 16 + 8), a1 = S(7 * 16 - 1); for (let i = a0; i < a1; ++i) { const u = (i - a0) / (a1 - a0), fc = 300 + 7000 * u * u, c = 1 - Math.exp(-2 * Math.PI * fc / sr), nn = rnd() * 2 - 1; lp += (nn - lp) * c; const y = (nn - lp) * u * u * .22; L[i] += y; R[i] += y * .96; } }
  // sidechain: gain dips at each kick and recovers in about 140 ms; ducks bass and leads
  const duck = new Float32Array(len).fill(1), rec = Math.floor(.14 * sr);
  for (const k of kicks) for (let i = 0; i < rec && k + i < len; ++i) { const d = .25 + .75 * Math.pow(i / rec, 1.6); if (d < duck[k + i]) duck[k + i] = d; }
  const hpL = []; let o = new MC.Audio(sr, len);
  for (let i = 0; i < len; ++i) { const d = duck[i]; o.l[i] = L[i] + (bl[i] + ll[i] * (spec.leadDuck === undefined ? 1 : spec.leadDuck)) * d + ll[i] * (1 - (spec.leadDuck === undefined ? 1 : spec.leadDuck)); o.r[i] = R[i] + (br[i] + lr[i] * (spec.leadDuck === undefined ? 1 : spec.leadDuck)) * d + lr[i] * (1 - (spec.leadDuck === undefined ? 1 : spec.leadDuck)); }
  // gentle glue: soft clip, then a short fade out of the tail, peak to about -3 dBFS
  let pk = 0; for (let i = 0; i < len; ++i) { o.l[i] = Math.tanh(o.l[i] * .9); o.r[i] = Math.tanh(o.r[i] * .9); pk = Math.max(pk, Math.abs(o.l[i]), Math.abs(o.r[i])); }
  const g = pk > 0 ? .7 / pk : 1, fadeN = Math.floor(.5 * sr); for (let i = 0; i < len; ++i) { const f = Math.min(1, (len - 1 - i) / fadeN); o.l[i] *= g * f; o.r[i] *= g * f; }
  return o;
}

const TRACKS = [
  { id: 'hardstyle', title: 'Euphoric hardstyle, 150 bpm, F# minor', bpm: 150, hard: true, clap: true, seed: 3, hat16: false,
    bass: { grid: 'octave-bounce-bass-fsm', voice: 'bass', gain: 1, oct: -1, opt: { cut: 520 } }, lead: { grid: 'euphoric-hs-fsm', voice: 'super', gain: 3, opt: { cut: 4800, det: 1.3 } } },
  { id: 'trance', title: 'Uplifting trance, 138 bpm, F# minor', bpm: 138, clap: true, seed: 5, hat16: true,
    bass: { grid: 'octave-bounce-bass-fsm', voice: 'bass', gain: .95, opt: { cut: 650 } }, lead: { grid: 'trance-anthem-fsm', voice: 'super', gain: 1.9, opt: { cut: 5600, det: 1 } } },
  { id: 'happy-hardcore', title: 'Happy hardcore, 170 bpm, F# minor', bpm: 170, clap: true, seed: 7, hat16: true,
    bass: { grid: 'offbeat-bass-hc-fsm', voice: 'bass', gain: .95, opt: { cut: 900 } }, lead: { grid: 'happy-kit-lead-fsm', voice: 'super', gain: 1.8, opt: { cut: 6200, det: 1.2 } } },
  { id: 'dnb', title: 'Drum and bass, 174 bpm, F minor', bpm: 174, kick: 'dnb', seed: 11,
    bass: { grid: 'dnb-reese-fm', voice: 'bass', gain: 1, oct: 0, opt: { cut: 520 } }, lead: { grid: 'dnb-anthem-lead-fm', voice: 'super', gain: 1.7, opt: { cut: 4200, det: .8 } } },
  { id: 'prog-house', title: 'Progressive house, 128 bpm, D major', bpm: 128, clap: true, seed: 13, hat16: true,
    bass: { grid: 'stadium-anthem-kit-d-bass', voice: 'bass', gain: .95, opt: { cut: 600 } }, lead: { grid: 'stadium-anthem-kit-d-lead', voice: 'pluck', gain: 2 }, lead2: { grid: 'stadium-anthem-kit-d-lead', voice: 'super', gain: 1, oct: 0, opt: { cut: 3800, det: .8 } } },
  { id: 'acid', title: 'Hard acid, 148 bpm, F# phrygian', bpm: 148, hard: true, clap: true, seed: 17, hat16: true, leadDuck: .5,
    bass: { grid: 'acid-hard-fsharp-phrygian-148', voice: 'bass', gain: .8, oct: -1, opt: { cut: 420 } }, lead: { grid: 'acid-hard-fsharp-phrygian-148', voice: 'acid', gain: 2.4, oct: 0, opt: { cut: 320, env: 2800, res: .16 } } }
];
function makeTrack(id, sr) { const t = TRACKS.find(x => x.id === id); return renderTrack(t, sr); }

root.DEMOTRACKS = { TRACKS, makeTrack, parseGrid, GRIDS };
if (typeof module !== 'undefined' && module.exports) module.exports = root.DEMOTRACKS;
})(typeof window !== 'undefined' ? window : globalThis);
