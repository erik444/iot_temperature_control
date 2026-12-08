import { useEffect, useRef, useState, type KeyboardEvent, type PointerEvent } from 'react'
import { nodeLabel, seriesColor } from '../colors'
import type { Series } from '../types'
import { formatTick, nearest, splitAtGaps, timeTicks, valueTicks } from './chartScale'

interface Props {
  series: Series[]
  windowS: number // shown time span, ending at "now"
  now: number
  gapS: number // break the line when readings are missing longer than this
  height?: number
}

const M = { top: 12, right: 96, bottom: 28, left: 44 }
const LABEL_GAP = 16 // minimum vertical distance between two end labels

function useWidth(ref: React.RefObject<HTMLDivElement | null>): number {
  const [width, setWidth] = useState(640)
  useEffect(() => {
    const el = ref.current
    if (!el || typeof ResizeObserver === 'undefined') return
    const ro = new ResizeObserver((entries) => setWidth(Math.max(320, entries[0].contentRect.width)))
    ro.observe(el)
    return () => ro.disconnect()
  }, [ref])
  return width
}

export function TemperatureChart({ series, windowS, now, gapS, height = 300 }: Props) {
  const wrapRef = useRef<HTMLDivElement>(null)
  const width = useWidth(wrapRef)
  const [hoverT, setHoverT] = useState<number | null>(null)

  const t0 = now - windowS
  const t1 = now
  const visible = series
    .map((s) => ({ node: s.node, points: s.points.filter((p) => p.t >= t0 && p.t <= t1) }))
    .filter((s) => s.points.length > 0)

  if (visible.length === 0) {
    return (
      <div ref={wrapRef} className="flex h-40 items-center justify-center text-[var(--text-secondary)]">
        No readings in this time range yet.
      </div>
    )
  }

  const values = visible.flatMap((s) => s.points.map((p) => p.v))
  const rawLo = Math.min(...values)
  const rawHi = Math.max(...values)
  const pad = Math.max(0.3, (rawHi - rawLo) * 0.1)
  const lo = rawLo - pad
  const hi = rawHi + pad

  const pw = width - M.left - M.right
  const ph = height - M.top - M.bottom
  const x = (t: number) => M.left + ((t - t0) / (t1 - t0)) * pw
  const y = (v: number) => M.top + (1 - (v - lo) / (hi - lo)) * ph
  const tOf = (px: number) => t0 + ((px - M.left) / pw) * (t1 - t0)

  const yTicks = valueTicks(lo, hi)
  const { ticks: xTicks, step: xStep } = timeTicks(t0, t1)

  // End labels: one per series at its last point, pushed apart so they do not overlap.
  const ends = visible
    .map((s) => {
      const last = s.points[s.points.length - 1]
      return { node: s.node, v: last.v, y: y(last.v) }
    })
    .sort((a, b) => a.y - b.y)
  for (let i = 1; i < ends.length; i++) {
    if (ends[i].y - ends[i - 1].y < LABEL_GAP) ends[i].y = ends[i - 1].y + LABEL_GAP
  }

  // Crosshair: snap to the reading closest to the pointer, then read every series there.
  let snapT: number | null = null
  if (hoverT !== null) {
    let best = Infinity
    for (const s of visible) {
      const p = nearest(s.points, hoverT)
      if (p && Math.abs(p.t - hoverT) < best) {
        best = Math.abs(p.t - hoverT)
        snapT = p.t
      }
    }
  }
  const readout =
    snapT === null
      ? []
      : visible.map((s) => {
          const p = nearest(s.points, snapT as number)
          const ok = p !== null && Math.abs(p.t - (snapT as number)) <= gapS
          return { node: s.node, v: ok && p ? p.v : null }
        })

  const onMove = (e: PointerEvent<SVGRectElement>) => {
    const rect = (e.currentTarget.ownerSVGElement as SVGSVGElement).getBoundingClientRect()
    setHoverT(tOf(e.clientX - rect.left))
  }
  const onKey = (e: KeyboardEvent<HTMLDivElement>) => {
    const stepS = windowS / 60
    if (e.key === 'ArrowLeft') setHoverT((h) => Math.max(t0, (h ?? t1) - stepS))
    else if (e.key === 'ArrowRight') setHoverT((h) => Math.min(t1, (h ?? t0) + stepS))
    else if (e.key === 'Escape') setHoverT(null)
    else return
    e.preventDefault()
  }

  const tipLeft = snapT === null ? 0 : x(snapT)
  const tipOnLeft = tipLeft > width - 200

  return (
    <div
      ref={wrapRef}
      className="relative outline-none focus-visible:ring-2 focus-visible:ring-[var(--series-1)]"
      tabIndex={0}
      onKeyDown={onKey}
      onBlur={() => setHoverT(null)}
      aria-label="Temperature chart. Use the left and right arrow keys to read values."
    >
      {visible.length >= 2 && (
        <ul className="mb-2 flex gap-4 text-sm text-[var(--text-secondary)]" aria-label="Legend">
          {visible.map((s) => (
            <li key={s.node} className="flex items-center gap-2">
              <svg width="16" height="4" aria-hidden="true">
                <line x1="0" y1="2" x2="16" y2="2" stroke={seriesColor(s.node)} strokeWidth="2" strokeLinecap="round" />
              </svg>
              {nodeLabel(s.node)}
            </li>
          ))}
        </ul>
      )}
      <svg width={width} height={height} role="img" aria-label="Temperature over time in degrees Celsius">
        {yTicks.map((v) => (
          <g key={`y${v}`}>
            <line x1={M.left} x2={M.left + pw} y1={y(v)} y2={y(v)} stroke="var(--grid)" strokeWidth="1" />
            <text x={M.left - 6} y={y(v)} dy="0.32em" textAnchor="end" fontSize="11" fill="var(--text-secondary)">
              {v.toFixed(v % 1 === 0 ? 0 : 1)}°
            </text>
          </g>
        ))}
        <line x1={M.left} x2={M.left + pw} y1={M.top + ph} y2={M.top + ph} stroke="var(--axis)" strokeWidth="1" />
        {xTicks.map((t) => (
          <text key={`x${t}`} x={x(t)} y={M.top + ph + 18} textAnchor="middle" fontSize="11" fill="var(--text-secondary)">
            {formatTick(t, xStep)}
          </text>
        ))}

        {visible.map((s) =>
          splitAtGaps(s.points, gapS).map((part, i) =>
            part.length === 1 ? (
              <circle key={`${s.node}-${i}`} cx={x(part[0].t)} cy={y(part[0].v)} r="2" fill={seriesColor(s.node)} />
            ) : (
              <polyline
                key={`${s.node}-${i}`}
                points={part.map((p) => `${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}`).join(' ')}
                fill="none"
                stroke={seriesColor(s.node)}
                strokeWidth="2"
                strokeLinejoin="round"
                strokeLinecap="round"
              />
            ),
          ),
        )}

        {ends.map((e) => (
          <g key={`end-${e.node}`}>
            <line x1={M.left + pw + 6} x2={M.left + pw + 18} y1={e.y} y2={e.y} stroke={seriesColor(e.node)} strokeWidth="2" strokeLinecap="round" />
            <text x={M.left + pw + 22} y={e.y} dy="0.32em" fontSize="12" fill="var(--text-primary)">
              {nodeLabel(e.node)} {e.v.toFixed(1)}°
            </text>
          </g>
        ))}

        {snapT !== null && (
          <g pointerEvents="none">
            <line x1={x(snapT)} x2={x(snapT)} y1={M.top} y2={M.top + ph} stroke="var(--text-secondary)" strokeWidth="1" />
            {readout.map((r) =>
              r.v === null ? null : (
                <circle key={`dot-${r.node}`} cx={x(snapT as number)} cy={y(r.v)} r="4" fill={seriesColor(r.node)} stroke="var(--surface-1)" strokeWidth="2" />
              ),
            )}
          </g>
        )}

        <rect
          x={M.left}
          y={M.top}
          width={pw}
          height={ph}
          fill="transparent"
          onPointerMove={onMove}
          onPointerLeave={() => setHoverT(null)}
        />
      </svg>

      {snapT !== null && (
        <div
          role="status"
          className="pointer-events-none absolute top-8 rounded-md border border-[var(--grid)] bg-[var(--surface-1)] px-3 py-2 text-sm shadow"
          style={tipOnLeft ? { right: width - tipLeft + 12 } : { left: tipLeft + 12 }}
        >
          <div className="text-xs text-[var(--text-secondary)]">
            {new Date(snapT * 1000).toLocaleString(undefined, { weekday: 'short', hour: '2-digit', minute: '2-digit', second: windowS <= 7200 ? '2-digit' : undefined, hour12: false })}
          </div>
          {readout.map((r) => (
            <div key={`tip-${r.node}`} className="flex items-center gap-2">
              <svg width="12" height="4" aria-hidden="true">
                <line x1="0" y1="2" x2="12" y2="2" stroke={seriesColor(r.node)} strokeWidth="2" strokeLinecap="round" />
              </svg>
              <span className="font-semibold tabular-nums">{r.v === null ? '—' : `${r.v.toFixed(2)} °C`}</span>
              <span className="text-[var(--text-secondary)]">{nodeLabel(r.node)}</span>
            </div>
          ))}
        </div>
      )}
    </div>
  )
}
