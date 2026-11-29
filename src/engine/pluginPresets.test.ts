import { readFileSync } from 'node:fs'
import { describe, expect, it } from 'vitest'
import { GOLDEN_PATH, PRESETS_PATH, goldenHeader, presetsHeader } from '../../scripts/gen-plugin-presets'

/**
 * The plugin's presets and its test values are generated from booster.ts.
 * If a preset or a mapping changes here and the files are not regenerated,
 * the plugin would stop matching the app: this fails until they are.
 */
describe('plugin presets', () => {
  it('plugin/dsp/Presets.h is up to date (npm run gen:plugin)', () => {
    expect(readFileSync(PRESETS_PATH, 'utf8')).toBe(presetsHeader())
  })
  it('plugin/tests/Golden.h is up to date (npm run gen:plugin)', () => {
    expect(readFileSync(GOLDEN_PATH, 'utf8')).toBe(goldenHeader())
  })
})
