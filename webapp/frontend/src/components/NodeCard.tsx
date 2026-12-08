import { nodeLabel, seriesColor } from '../colors'
import type { NodeLatest } from '../types'

export const STALE_AFTER_S = 10

interface Props {
  latest: NodeLatest
  now: number
}

function formatAge(s: number): string {
  if (s < 60) return `${Math.max(0, Math.round(s))} s ago`
  if (s < 3600) return `${Math.round(s / 60)} min ago`
  return `${Math.round(s / 3600)} h ago`
}

export function NodeCard({ latest, now }: Props) {
  const age = now - latest.ts
  const stale = age > STALE_AFTER_S
  return (
    <section
      aria-label={`${nodeLabel(latest.node)} sensor`}
      className="rounded-lg border border-[var(--grid)] bg-[var(--surface-1)] p-4"
    >
      <div className="flex items-center gap-2 text-sm text-[var(--text-secondary)]">
        <svg width="16" height="4" aria-hidden="true">
          <line x1="0" y1="2" x2="16" y2="2" stroke={seriesColor(latest.node)} strokeWidth="3" strokeLinecap="round" />
        </svg>
        <span>{nodeLabel(latest.node)}</span>
        <span className="text-xs">({latest.node})</span>
      </div>
      <div className="mt-2 text-4xl font-semibold tabular-nums">
        {latest.temperature_c.toFixed(2)} <span className="text-xl font-normal">°C</span>
      </div>
      <div className="mt-1 flex items-center gap-2 text-sm">
        {stale ? (
          <span className="flex items-center gap-1 font-medium text-[var(--status-warning)]">
            <span aria-hidden="true">⚠</span> Stale
          </span>
        ) : (
          <span className="flex items-center gap-1 font-medium text-[var(--status-good)]">
            <span aria-hidden="true">●</span> Live
          </span>
        )}
        <span className="text-[var(--text-secondary)]">updated {formatAge(age)}</span>
      </div>
    </section>
  )
}
