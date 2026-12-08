import { nodeLabel } from '../colors'
import type { Series } from '../types'

interface Props {
  series: Series[]
  windowS: number
  now: number
  rows?: number
}

/** Table view of the chart: the average of each node in equal time buckets, newest first. */
export function DataTable({ series, windowS, now, rows = 30 }: Props) {
  const bucketS = windowS / rows
  const t0 = now - windowS
  const table: { t: number; values: (number | null)[] }[] = []
  for (let i = rows - 1; i >= 0; i--) {
    const start = t0 + i * bucketS
    const values = series.map((s) => {
      const vs = s.points.filter((p) => p.t >= start && p.t < start + bucketS).map((p) => p.v)
      return vs.length ? vs.reduce((a, b) => a + b, 0) / vs.length : null
    })
    if (values.some((v) => v !== null)) table.push({ t: start + bucketS, values })
  }
  return (
    <table className="w-full text-sm tabular-nums">
      <caption className="sr-only">Average temperature in degrees Celsius for each time interval</caption>
      <thead>
        <tr className="text-left text-[var(--text-secondary)]">
          <th className="py-1 font-medium">Until</th>
          {series.map((s) => (
            <th key={s.node} className="py-1 font-medium">{nodeLabel(s.node)} (°C)</th>
          ))}
        </tr>
      </thead>
      <tbody>
        {table.map((row) => (
          <tr key={row.t} className="border-t border-[var(--grid)]">
            <td className="py-1">
              {new Date(row.t * 1000).toLocaleString(undefined, { weekday: 'short', hour: '2-digit', minute: '2-digit', hour12: false })}
            </td>
            {row.values.map((v, i) => (
              <td key={series[i].node} className="py-1">{v === null ? '—' : v.toFixed(2)}</td>
            ))}
          </tr>
        ))}
      </tbody>
    </table>
  )
}
