import { describe, expect, it } from 'vitest'
import type { Loop } from '../engine/types'
import { EXPORT_PEAK, compressedCount, effectCount, exportTempo, exportable, normalizeGain, normalizePeak, prerollCycles, uniqueNames } from './stackExport'

const buffer = {} as AudioBuffer
const L = (over: Partial<Loop>): Loop => ({ id: 'x', name: 'x', url: '', bpm: 90, bars: 2, kind: 'sample', gain: 0.15, buffer, ...over })

describe('stack export', () => {
  it('renders at the master tempo, doubled for a 2x track', () => {
    expect(exportTempo(100, 1)).toBe(100)
    expect(exportTempo(100, 2)).toBe(200)
  })
  it('keeps file names apart when two tracks share one', () => {
    expect(uniqueNames(['a 100bpm.wav', 'b 100bpm.wav', 'a 100bpm.wav', 'a 100bpm.wav'])).toEqual(['a 100bpm.wav', 'b 100bpm.wav', 'a 100bpm (2).wav', 'a 100bpm (3).wav'])
    expect(uniqueNames(['take', 'take'])).toEqual(['take', 'take (2)'])
  })
  it('exports the drums and the samples that are loaded, drums first', () => {
    const tracks = [
      { loop: L({ id: 'a' }), speed: 1 as const },
      { loop: L({ id: 'd', kind: 'drums' }), speed: 1 as const },
      { loop: L({ id: 'b', buffer: undefined }), speed: 2 as const }, // still loading
      { loop: L({ id: 'c' }), speed: 2 as const },
    ]
    expect(exportable(tracks).map((t) => t.loop.id)).toEqual(['d', 'a', 'c'])
  })
  it('exports a stack that is only a drum loop', () => {
    expect(exportable([{ loop: L({ id: 'd', kind: 'drums' }), speed: 1 as const }]).map((t) => t.loop.id)).toEqual(['d'])
  })
  it('counts the tracks that only exist as MP3 copies', () => {
    const tracks = [
      { loop: L({ storagePath: 'u/a.web.mp3' }), speed: 1 as const },
      { loop: L({ storagePath: 'u/b.wav' }), speed: 1 as const },
      { loop: L({}), speed: 1 as const }, // a take still in memory: full quality
    ]
    expect(compressedCount(tracks)).toBe(1)
  })

  it('brings every file to the same peak, whatever its own level', () => {
    expect(EXPORT_PEAK).toBeCloseTo(0.8913, 4) // 1 dB below full scale
    const quiet = [Float32Array.from([0.01, -0.02, 0.005])]
    const loud = [Float32Array.from([0.4, -1.6, 0.9]), Float32Array.from([0.2, 0.8, -0.3])] // an effect pushed it past full scale
    normalizePeak(quiet)
    normalizePeak(loud)
    const peak = (cs: Float32Array[]) => Math.max(...cs.flatMap((c) => [...c].map(Math.abs)))
    expect(peak(quiet)).toBeCloseTo(EXPORT_PEAK, 6)
    expect(peak(loud)).toBeCloseTo(EXPORT_PEAK, 6)
    // stereo balance is kept: both channels get the same gain
    expect(loud[1]![1]! / loud[0]![1]!).toBeCloseTo(0.8 / -1.6, 6)
  })
  it('leaves silence alone', () => {
    expect(normalizeGain(0)).toBe(1)
    const silent = [new Float32Array(4)]
    expect(normalizePeak(silent)).toBe(1)
    expect([...silent[0]!]).toEqual([0, 0, 0, 0])
  })
  it('runs the loop for at least a second before the pass it keeps, in whole passes', () => {
    expect(prerollCycles(4.8)).toBe(1)
    expect(prerollCycles(1.2)).toBe(1)
    expect(prerollCycles(0.6)).toBe(2)
    expect(prerollCycles(0.3)).toBe(4)
  })
  it('counts the tracks rendered through their effect', () => {
    const tracks = [
      { loop: L({}), speed: 1 as const, boost: { on: true, preset: 'slam' } },
      { loop: L({}), speed: 1 as const, boost: { on: false, preset: 'slam' } },
      { loop: L({}), speed: 1 as const },
    ]
    expect(effectCount(tracks)).toBe(1)
  })
})
