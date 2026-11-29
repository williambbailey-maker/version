// Null test: how closely does the C++ effect match the web app's?
//
// Renders the same audio through src/engine/booster.ts in Chromium (an
// OfflineAudioContext, so it is the browser's real Web Audio nodes) and
// through the C++ port, for every preset, and prints the difference.
//
//   1. npm run dev                      (serves the app's source on :5173)
//   2. cmake -S plugin -B build -DLOOPLAB_BUILD_PLUGIN=OFF && cmake --build build
//   3. RENDER=build/looplab_render node plugin/tests/null-test.mjs [preset-id]
//
// Needs Playwright with Chromium available to Node. Set SR=48000 for the
// other common rate, and SEARCH=1 to line up the wow LFO phase on the wow
// presets (their phase is free-running, so it has to be found first).
import { chromium } from 'playwright'
import { mkdtempSync, writeFileSync, readFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { execFileSync } from 'node:child_process'
const DIR = mkdtempSync(join(tmpdir(), 'looplab-null-')), RENDER = process.env.RENDER ?? 'build/looplab_render'
const only = process.argv[2]
const browser = await chromium.launch(process.env.CHROMIUM ? { executablePath: process.env.CHROMIUM } : {})
const page = await browser.newPage()
await page.goto(process.env.APP_URL ?? 'http://localhost:5173/')
const b64 = (s) => new Float32Array(Uint8Array.from(Buffer.from(s, 'base64')).buffer)
// the shared input: 1 s of silence, then 6 s of the dev drum loop (looped), stereo
const SR = Number(process.env.SR ?? 44100)
const input = await page.evaluate(async (sr) => {
  const raw = await (await fetch('/dev/drums-100.wav')).arrayBuffer()
  const dec = await new OfflineAudioContext(2, 1, sr).decodeAudioData(raw)
  const n = Math.round(7.5 * sr), lead = sr
  const L = new Float32Array(n), R = new Float32Array(n)
  const a = dec.getChannelData(0), b = dec.numberOfChannels > 1 ? dec.getChannelData(1) : a
  for (let i = 0; i < 6 * sr; i++) { L[lead + i] = a[i % a.length]; R[lead + i] = 0.8 * b[(i + 37) % b.length] }
  const enc = (f) => { let s = ''; const u = new Uint8Array(f.buffer); for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode(...u.subarray(i, i + 0x8000)); return btoa(s) }
  window.__in = { L, R, sr, n }; window.__enc = enc
  return { L: enc(L), R: enc(R), n }
}, SR)
const inL = b64(input.L), inR = b64(input.R), n = input.n
const inter = new Float32Array(n * 2); for (let i = 0; i < n; i++) { inter[2 * i] = inL[i]; inter[2 * i + 1] = inR[i] }
writeFileSync(`${DIR}/in.f32`, Buffer.from(inter.buffer))
const presets = await page.evaluate(async () => (await import('/src/engine/booster.ts')).BOOST_PRESETS.map((p) => ({ id: p.id, name: p.name, wow: p.params.wow, wowSpeed: p.params.wowSpeed })))
const sr = SR, tau = 0.01
const lfoOffset = (hz) => ((440 - hz) / sr) / (1 - Math.exp(-1 / (tau * sr)))
const db = (x) => (x > 0 ? (10 * Math.log10(x)).toFixed(1) : '-inf')
const rows = []
for (const p of presets) {
  if (only && p.id !== only) continue
  const ref = await page.evaluate(async (id) => {
    const { Booster, boostPreset } = await import('/src/engine/booster.ts')
    const { L, R, sr, n } = window.__in
    const ctx = new OfflineAudioContext(2, n, sr)
    const buf = ctx.createBuffer(2, n, sr); buf.copyToChannel(L, 0); buf.copyToChannel(R, 1)
    const src = ctx.createBufferSource(); src.buffer = buf
    const fx = new Booster(ctx)
    fx.apply(boostPreset(id).params, 0); fx.setOn(true, 0)
    src.connect(fx.input); fx.output.connect(ctx.destination); src.start(0)
    const out = await ctx.startRendering()
    return { L: window.__enc(out.getChannelData(0)), R: window.__enc(out.getChannelData(1)) }
  }, p.id)
  const rL = b64(ref.L), rR = b64(ref.R)
  const wowPh = lfoOffset(p.wowSpeed / 60) % 1, flPh = lfoOffset(6.5) % 1
  const from0 = Math.round(1.2 * sr)
  const run = (a, b) => { execFileSync(RENDER, [p.id, String(sr), `${DIR}/in.f32`, `${DIR}/out.f32`, '128', String(a), String(b)], { stdio: 'pipe' }); return new Float32Array(readFileSync(`${DIR}/out.f32`).buffer.slice(0)) }
  const score = (o) => { let e2 = 0; for (let i = from0; i < n; i += 3) { const e = rL[i] - o[2 * i]; e2 += e * e } return e2 }
  let bw = wowPh, bf = flPh
  if (process.env.SEARCH && p.wow > 0) {
    for (const [span, steps] of [[1, 100], [0.02, 40], [0.001, 40], [0.00006, 40], [0.000004, 40], [0.0000003, 30]]) {
      let best = Infinity, arg = bw
      for (let k = 0; k <= steps; k++) { const a = (bw - span / 2 + (span * k) / steps + 2) % 1; const sc = score(run(a, bf)); if (sc < best) { best = sc; arg = a } }
      bw = arg; best = Infinity; arg = bf
      for (let k = 0; k <= steps; k++) { const b = (bf - span / 2 + (span * k) / steps + 2) % 1; const sc = score(run(bw, b)); if (sc < best) { best = sc; arg = b } }
      bf = arg
    }
    console.log(`  phases: wow estimate ${wowPh.toFixed(7)} best ${bw.toFixed(7)} | flutter estimate ${flPh.toFixed(7)} best ${bf.toFixed(7)}`)
  }
  const o = run(bw, bf)
  // compare after the control ramps have settled (from 1.2 s on)
  const from = Math.round(1.2 * sr)
  let err = 0, pow = 0, maxd = 0, peak = 0
  for (let i = from; i < n; i++) { for (const [r, c] of [[rL[i], o[2 * i]], [rR[i], o[2 * i + 1]]]) { const e = r - c; err += e * e; pow += r * r; if (Math.abs(e) > maxd) maxd = Math.abs(e); if (Math.abs(r) > peak) peak = Math.abs(r) } }
  // best lag, to catch a latency mismatch
  let best = -Infinity, lag = 0
  for (let d = -400; d <= 400; d++) { let acc = 0; for (let i = from + 500; i < from + 30000; i += 5) acc += rL[i] * o[2 * (i + d)]; if (acc > best) { best = acc; lag = d } }
  rows.push({ preset: p.name, wow: p.wow, residualDb: db(err / pow), maxDiff: maxd.toExponential(1), refPeak: peak.toFixed(3), lag })
  console.log(`${p.name.padEnd(30)} wow ${String(p.wow).padStart(3)}  residual ${db(err / pow).padStart(7)} dB  max diff ${maxd.toExponential(1)}  peak ${peak.toFixed(3)}  lag ${lag}`)
}
await browser.close()
