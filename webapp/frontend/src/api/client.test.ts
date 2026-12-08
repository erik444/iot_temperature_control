import { describe, expect, it } from 'vitest'
import { appendPoint } from './client'

describe('appendPoint', () => {
  it('adds the point and drops points outside the window', () => {
    const pts = [{ t: 0, v: 1 }, { t: 50, v: 2 }]
    expect(appendPoint(pts, { t: 100, v: 3 }, 60)).toEqual([{ t: 50, v: 2 }, { t: 100, v: 3 }])
    expect(pts).toHaveLength(2) // input not changed
  })
})
