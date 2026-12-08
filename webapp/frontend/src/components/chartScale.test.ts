import { describe, expect, it } from 'vitest'
import { nearest, splitAtGaps, timeTicks, valueTicks } from './chartScale'

describe('chartScale', () => {
  it('makes round value ticks inside the range', () => {
    expect(valueTicks(20.1, 22.9)).toEqual([20.5, 21, 21.5, 22, 22.5])
  })

  it('makes at most 7 time ticks, at round times', () => {
    const { ticks, step } = timeTicks(1_800_000_000, 1_800_003_600)
    expect(step).toBe(600)
    expect(ticks.length).toBeLessThanOrEqual(7)
    for (const t of ticks) expect((t - new Date(t * 1000).getTimezoneOffset() * -60) % 600).toBe(0)
  })

  it('splits a line at gaps', () => {
    const pts = [1, 2, 3, 20, 21].map((t) => ({ t, v: 0 }))
    expect(splitAtGaps(pts, 10).map((p) => p.length)).toEqual([3, 2])
  })

  it('finds the nearest point', () => {
    const pts = [10, 20, 30].map((t) => ({ t, v: t }))
    expect(nearest(pts, 24)?.t).toBe(20)
    expect(nearest(pts, 26)?.t).toBe(30)
    expect(nearest([], 5)).toBeNull()
  })
})
