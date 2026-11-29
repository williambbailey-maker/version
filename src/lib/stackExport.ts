/**
 * Export what is in the stack: the drum loop and every sample, each
 * rendered at the tempo it is playing at, as 24-bit WAV, straight from
 * the audio the app already has loaded. Nothing has to be picked from disk.
 *
 * The render is the same varispeed the engine applies live, so the files
 * line up with the drums exactly as heard. Levels and effects are not
 * applied: these are clean copies for mixing elsewhere.
 */
import type { Loop } from '../engine/types'
import { isCompressed } from './loops'
import { exportName, renderAtTempo } from './retempo'
import { audioBufferToWav } from './wav'
import { buildZip } from './zip'

export type StackTrack = { loop: Loop; speed: 1 | 2 }

/** The tempo a track is rendered at: the master tempo, doubled for a 2x track. */
export function exportTempo(masterBPM: number, speed: 1 | 2): number {
  return masterBPM * speed
}

/** File names for a batch, with " (2)", " (3)" added where two tracks share a name. */
export function uniqueNames(names: readonly string[]): string[] {
  const seen = new Map<string, number>()
  return names.map((name) => {
    const n = (seen.get(name) ?? 0) + 1
    seen.set(name, n)
    if (n === 1) return name
    const dot = name.lastIndexOf('.')
    return dot > 0 ? `${name.slice(0, dot)} (${n})${name.slice(dot)}` : `${name} (${n})`
  })
}

/** Tracks that can be exported: drums first, then samples, each with its audio already decoded. */
export function exportable(tracks: readonly StackTrack[]): StackTrack[] {
  const loaded = tracks.filter((t) => !!t.loop.buffer)
  return [...loaded.filter((t) => t.loop.kind === 'drums'), ...loaded.filter((t) => t.loop.kind !== 'drums')]
}

/** How many of the tracks come from compressed library copies rather than full-quality audio. */
export function compressedCount(tracks: readonly StackTrack[]): number {
  return tracks.filter((t) => !!t.loop.storagePath && isCompressed(t.loop)).length
}

export type StackExport = { blob: Blob; filename: string; count: number }

/** Render every exportable track at the master tempo. One track gives a WAV, several a ZIP. */
export async function exportStack(tracks: readonly StackTrack[], masterBPM: number): Promise<StackExport> {
  const list = exportable(tracks)
  if (list.length === 0) throw new Error('There is nothing in the stack to export.')
  const names = uniqueNames(list.map((t) => exportName(t.loop.name, masterBPM)))
  const files: { name: string; blob: Blob }[] = []
  for (const [i, t] of list.entries()) {
    const out = await renderAtTempo(t.loop.buffer!, t.loop.bpm, t.loop.bars, exportTempo(masterBPM, t.speed), t.loop.startOffset ?? 0)
    files.push({ name: names[i]!, blob: audioBufferToWav(out, 24) })
  }
  if (files.length === 1) return { blob: files[0]!.blob, filename: files[0]!.name, count: 1 }
  const entries = []
  for (const f of files) entries.push({ name: f.name, data: new Uint8Array(await f.blob.arrayBuffer()) })
  return { blob: new Blob([buildZip(entries)], { type: 'application/zip' }), filename: `looplab stack ${masterBPM}bpm.zip`, count: files.length }
}
