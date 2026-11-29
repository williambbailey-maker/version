/**
 * Export what is in the stack: the drum loop and every sample, each
 * rendered at the tempo it is playing at, as 24-bit WAV, straight from
 * the audio the app already has loaded. Nothing has to be picked from disk.
 *
 * - Tempo: the same varispeed the engine applies live, so the files line
 *   up with the drums exactly as heard.
 * - Effects: a track whose FX is on is rendered through the same chain,
 *   with its preset.
 * - Level: the mixer's faders, mutes and master are ignored. Every file is
 *   brought to the same peak level instead, so they arrive in a session at
 *   a consistent volume and an effect can never clip the file.
 */
import { Booster, boostPreset, boosterLatencyFrames } from '../engine/booster'
import type { BoostState } from '../engine/engine'
import type { Loop } from '../engine/types'
import { isCompressed } from './loops'
import { barsSeconds, exportName } from './retempo'
import { encodeWav } from './wav'
import { buildZip } from './zip'

export type StackTrack = { loop: Loop; speed: 1 | 2; boost?: BoostState | null }

/** Every exported file peaks here: 1 dB below full scale. */
export const EXPORT_PEAK = Math.pow(10, -1 / 20)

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

/** How many of the tracks are rendered through their effect. */
export function effectCount(tracks: readonly StackTrack[]): number {
  return tracks.filter((t) => t.boost?.on).length
}

/** The gain that brings a file's peak to `target`. Silence is left alone. */
export function normalizeGain(peak: number, target = EXPORT_PEAK): number {
  return peak > 0 ? target / peak : 1
}

/** Bring every channel to the shared peak level, in place. Returns the gain used. */
export function normalizePeak(channels: Float32Array[], target = EXPORT_PEAK): number {
  let peak = 0
  for (const c of channels) for (let i = 0; i < c.length; i++) peak = Math.max(peak, Math.abs(c[i]!))
  const gain = normalizeGain(peak, target)
  if (gain !== 1) for (const c of channels) for (let i = 0; i < c.length; i++) c[i] = c[i]! * gain
  return gain
}

/**
 * Whole passes of the loop to run before the pass that is kept, when an
 * effect is on: at least a second, so the compressor and the control ramps
 * have settled and the file starts as the loop sounds once it is going
 * round, not as it sounds in its first instant.
 */
export function prerollCycles(loopSeconds: number): number {
  return Math.max(1, Math.ceil(1 / loopSeconds))
}

/** Render one track: tempo-matched, through its effect if on, at the shared level. */
export async function renderTrack(track: StackTrack, masterBPM: number): Promise<{ channels: Float32Array[]; sampleRate: number }> {
  const { loop } = track
  const buffer = loop.buffer!
  const sr = buffer.sampleRate
  const target = exportTempo(masterBPM, track.speed)
  const seconds = barsSeconds(loop.bars, target)
  const frames = Math.round(seconds * sr)
  const fx = track.boost?.on ? track.boost : null
  const preroll = fx ? Math.round(prerollCycles(seconds) * seconds * sr) : 0
  // The effect's output is late by its lookahead; start the kept pass that much later so the file stays on the grid.
  const latency = fx ? boosterLatencyFrames(sr) : 0

  const ctx = new OfflineAudioContext(buffer.numberOfChannels, Math.max(1, preroll + latency + frames), sr)
  const src = ctx.createBufferSource()
  const offset = loop.startOffset ?? 0
  src.buffer = buffer
  src.playbackRate.value = target / loop.bpm
  src.loop = true
  src.loopStart = offset
  src.loopEnd = Math.min(offset + barsSeconds(loop.bars, loop.bpm), buffer.duration)
  if (fx) {
    const booster = new Booster(ctx)
    booster.apply(boostPreset(fx.preset).params, 0)
    booster.setOn(true, 0)
    src.connect(booster.input)
    booster.output.connect(ctx.destination)
  } else {
    src.connect(ctx.destination)
  }
  src.start(0, offset)
  const out = await ctx.startRendering()

  const from = preroll + latency
  const channels: Float32Array[] = []
  for (let c = 0; c < out.numberOfChannels; c++) channels.push(out.getChannelData(c).slice(from, from + frames))
  normalizePeak(channels)
  return { channels, sampleRate: sr }
}

export type StackExport = { blob: Blob; filename: string; count: number }

/** Render every exportable track at the master tempo. One track gives a WAV, several a ZIP. */
export async function exportStack(tracks: readonly StackTrack[], masterBPM: number): Promise<StackExport> {
  const list = exportable(tracks)
  if (list.length === 0) throw new Error('There is nothing in the stack to export.')
  const names = uniqueNames(list.map((t) => exportName(t.loop.name, masterBPM)))
  const files: { name: string; blob: Blob }[] = []
  for (const [i, t] of list.entries()) {
    const { channels, sampleRate } = await renderTrack(t, masterBPM)
    files.push({ name: names[i]!, blob: new Blob([encodeWav(channels, sampleRate, 24)], { type: 'audio/wav' }) })
  }
  if (files.length === 1) return { blob: files[0]!.blob, filename: files[0]!.name, count: 1 }
  const entries = []
  for (const f of files) entries.push({ name: f.name, data: new Uint8Array(await f.blob.arrayBuffer()) })
  return { blob: new Blob([buildZip(entries)], { type: 'application/zip' }), filename: `looplab stack ${masterBPM}bpm.zip`, count: files.length }
}
