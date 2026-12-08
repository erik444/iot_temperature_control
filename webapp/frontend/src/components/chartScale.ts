// Pure helpers for the temperature chart: ticks, gaps and nearest points.
import type { Point } from '../types'

const VALUE_STEPS = [0.1, 0.2, 0.25, 0.5, 1, 2, 2.5, 5, 10]
const TIME_STEPS = [60, 300, 600, 900, 1800, 3600, 3 * 3600, 6 * 3600, 12 * 3600, 86400, 2 * 86400]

export function valueTicks(lo: number, hi: number, maxTicks = 6): number[] {
  const step = VALUE_STEPS.find((s) => (hi - lo) / s <= maxTicks) ?? 20
  const ticks: number[] = []
  for (let v = Math.ceil(lo / step) * step; v <= hi + 1e-9; v += step) {
    ticks.push(Math.round(v * 100) / 100)
  }
  return ticks
}

/** Time ticks at round local times (for example each 10 minutes, or each midnight). */
export function timeTicks(t0: number, t1: number, maxTicks = 7): { ticks: number[]; step: number } {
  const step = TIME_STEPS.find((s) => (t1 - t0) / s <= maxTicks) ?? 7 * 86400
  const tz = new Date(t0 * 1000).getTimezoneOffset() * 60 // seconds, positive west of UTC
  const ticks: number[] = []
  for (let t = Math.ceil((t0 - tz) / step) * step + tz; t <= t1; t += step) ticks.push(t)
  return { ticks, step }
}

export function formatTick(t: number, step: number): string {
  const d = new Date(t * 1000)
  if (step >= 86400) return d.toLocaleDateString(undefined, { weekday: 'short', day: 'numeric' })
  return d.toLocaleTimeString(undefined, { hour: '2-digit', minute: '2-digit', hour12: false })
}

/** Split a line where readings are missing for longer than gapS seconds. */
export function splitAtGaps(points: Point[], gapS: number): Point[][] {
  const parts: Point[][] = []
  let cur: Point[] = []
  for (const p of points) {
    if (cur.length && p.t - cur[cur.length - 1].t > gapS) {
      parts.push(cur)
      cur = []
    }
    cur.push(p)
  }
  if (cur.length) parts.push(cur)
  return parts
}

/** Point closest in time to t (points sorted by time), or null. */
export function nearest(points: Point[], t: number): Point | null {
  if (!points.length) return null
  let lo = 0
  let hi = points.length - 1
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1
    if (points[mid].t < t) lo = mid
    else hi = mid
  }
  return Math.abs(points[lo].t - t) <= Math.abs(points[hi].t - t) ? points[lo] : points[hi]
}
