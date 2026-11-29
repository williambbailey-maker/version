import { describe, expect, it } from 'vitest'
import type { Loop } from '../engine/types'
import { compressedCount, exportTempo, exportable, uniqueNames } from './stackExport'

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
  it('exports samples that are loaded, and leaves the drums out', () => {
    const tracks = [
      { loop: L({ id: 'd', kind: 'drums' }), speed: 1 as const },
      { loop: L({ id: 'a' }), speed: 1 as const },
      { loop: L({ id: 'b', buffer: undefined }), speed: 2 as const }, // still loading
    ]
    expect(exportable(tracks).map((t) => t.loop.id)).toEqual(['a'])
  })
  it('counts the tracks that only exist as MP3 copies', () => {
    const tracks = [
      { loop: L({ storagePath: 'u/a.web.mp3' }), speed: 1 as const },
      { loop: L({ storagePath: 'u/b.wav' }), speed: 1 as const },
      { loop: L({}), speed: 1 as const }, // a take still in memory: full quality
    ]
    expect(compressedCount(tracks)).toBe(1)
  })
})
