import { useEffect, useState } from 'react'
import { appendPoint, fetchHealth, fetchHistory, fetchNodes, fetchRaw, openLive } from './api/client'
import { DataTable } from './components/DataTable'
import { NodeCard } from './components/NodeCard'
import { TemperatureChart } from './components/TemperatureChart'
import type { Health, NodeLatest, Range, Reading, Series } from './types'

const RANGES: Record<Range, { label: string; windowS: number; gapS: number }> = {
  hour: { label: 'Last hour', windowS: 3600, gapS: 10 },
  week: { label: 'Last 7 days', windowS: 7 * 86400, gapS: 180 },
}

/** Load everything the page needs for one time range. No React state here. */
async function fetchDashboard(r: Range): Promise<{ nodes: NodeLatest[]; series: Series[]; health: Health }> {
  const nodes = await fetchNodes()
  const series = await Promise.all(
    nodes.map(async (n) => ({
      node: n.node,
      points: r === 'hour' ? await fetchRaw(n.node, 60) : await fetchHistory(n.node, 168),
    })),
  )
  return { nodes, series, health: await fetchHealth() }
}

export default function App() {
  const [range, setRange] = useState<Range>('hour')
  const [latest, setLatest] = useState<Record<string, NodeLatest>>({})
  const [series, setSeries] = useState<Series[]>([])
  const [health, setHealth] = useState<Health | null>(null)
  const [live, setLive] = useState(false)
  const [loading, setLoading] = useState(true)
  const [error, setError] = useState<string | null>(null)
  const [showTable, setShowTable] = useState(false)
  const [now, setNow] = useState(() => Date.now() / 1000)

  // Clock for the "updated ... ago" text and the moving chart window.
  useEffect(() => {
    const id = setInterval(() => setNow(Date.now() / 1000), 1000)
    return () => clearInterval(id)
  }, [])

  useEffect(() => {
    let cancelled = false
    const run = () =>
      fetchDashboard(range)
        .then((d) => {
          if (cancelled) return
          setLatest(Object.fromEntries(d.nodes.map((n) => [n.node, n])))
          setSeries(d.series)
          setHealth(d.health)
          setError(null)
        })
        .catch((e: unknown) => {
          if (!cancelled) setError(e instanceof Error ? e.message : String(e))
        })
        .finally(() => {
          if (!cancelled) setLoading(false)
        })
    run()
    // The 7-day view has 1-minute points: reload it once a minute.
    const id = setInterval(() => {
      if (range === 'week') run()
      else fetchHealth().then((h) => !cancelled && setHealth(h)).catch(() => {})
    }, 60000)
    return () => {
      cancelled = true
      clearInterval(id)
    }
  }, [range])

  useEffect(() => {
    const onReading = (r: Reading) => {
      setLatest((prev) => ({ ...prev, [r.node]: { node: r.node, ts: r.ts, temperature_c: r.temperature_c, age_s: 0 } }))
      if (range !== 'hour') return
      setSeries((prev) => {
        const p = { t: r.ts, v: r.temperature_c }
        const found = prev.some((s) => s.node === r.node)
        const next = prev.map((s) => (s.node === r.node ? { ...s, points: appendPoint(s.points, p, RANGES.hour.windowS) } : s))
        return found ? next : [...next, { node: r.node, points: [p] }]
      })
    }
    return openLive(onReading, setLive)
  }, [range])

  const nodes = Object.values(latest).sort((a, b) => a.node.localeCompare(b.node))
  const cfg = RANGES[range]

  return (
    <main className="mx-auto max-w-5xl p-4 sm:p-8">
      <header className="mb-6">
        <h1 className="text-2xl font-semibold">Home IoT sensors</h1>
        <p className="text-sm text-[var(--text-secondary)]">Temperature from the ESP32 and the Raspberry Pi 2, once per second.</p>
      </header>

      {error && (
        <p role="alert" className="mb-4 rounded-md border border-[var(--status-warning)] p-3 text-sm">
          <span aria-hidden="true">⚠ </span>Cannot load data: {error}
        </p>
      )}

      <div className="mb-6 grid gap-4 sm:grid-cols-2">
        {nodes.map((n) => (
          <NodeCard key={n.node} latest={n} now={now} />
        ))}
        {!loading && nodes.length === 0 && <p className="text-[var(--text-secondary)]">No sensor has sent data yet.</p>}
      </div>

      <div className="mb-3 flex items-center gap-2" role="group" aria-label="Time range">
        {(Object.keys(RANGES) as Range[]).map((r) => (
          <button
            key={r}
            type="button"
            aria-pressed={range === r}
            onClick={() => {
              if (r !== range) setLoading(true)
              setRange(r)
            }}
            className={`rounded-md border px-3 py-1 text-sm ${
              range === r ? 'border-[var(--text-primary)] font-semibold' : 'border-[var(--grid)] text-[var(--text-secondary)]'
            }`}
          >
            {RANGES[r].label}
          </button>
        ))}
        <button
          type="button"
          aria-pressed={showTable}
          onClick={() => setShowTable((v) => !v)}
          className="ml-auto rounded-md border border-[var(--grid)] px-3 py-1 text-sm text-[var(--text-secondary)]"
        >
          {showTable ? 'Show chart' : 'Show table'}
        </button>
      </div>

      <section
        aria-label="Temperature history"
        className={`rounded-lg border border-[var(--grid)] bg-[var(--surface-1)] p-4 transition-opacity ${loading ? 'opacity-60' : ''}`}
      >
        {showTable ? (
          <DataTable series={series} windowS={cfg.windowS} now={now} />
        ) : (
          <TemperatureChart series={series} windowS={cfg.windowS} now={now} gapS={cfg.gapS} />
        )}
      </section>

      <footer className="mt-4 flex flex-wrap gap-x-4 text-xs text-[var(--text-secondary)]">
        <span>Live updates: {live ? 'connected' : 'reconnecting…'}</span>
        {health && (
          <>
            <span>Broker: {health.mqtt_connected ? 'connected' : 'not connected'}</span>
            <span>{health.raw_rows.toLocaleString()} readings stored</span>
            <span>{health.minute_rows.toLocaleString()} minute averages</span>
            <span>Backend up {Math.round(health.uptime_s / 60)} min</span>
          </>
        )}
      </footer>
    </main>
  )
}
