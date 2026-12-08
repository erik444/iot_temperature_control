import type { Health, MinutePoint, NodeLatest, Point, RawPoint, Reading } from '../types'

async function getJson<T>(url: string): Promise<T> {
  const resp = await fetch(url)
  if (!resp.ok) throw new Error(`${url}: HTTP ${resp.status}`)
  return (await resp.json()) as T
}

export const fetchNodes = () => getJson<NodeLatest[]>('/api/nodes')
export const fetchHealth = () => getJson<Health>('/api/health')

export async function fetchRaw(node: string, minutes: number): Promise<Point[]> {
  const q = new URLSearchParams({ node, minutes: String(minutes) })
  const rows = await getJson<RawPoint[]>(`/api/readings?${q}`)
  return rows.map((r) => ({ t: r.ts, v: r.temperature_c }))
}

export async function fetchHistory(node: string, hours: number): Promise<Point[]> {
  const q = new URLSearchParams({ node, hours: String(hours) })
  const rows = await getJson<MinutePoint[]>(`/api/history?${q}`)
  return rows.map((r) => ({ t: r.minute + 30, v: r.avg })) // plot at the middle of the minute
}

/** Add a live point to a line and drop points older than the window. */
export function appendPoint(points: Point[], p: Point, windowS: number): Point[] {
  const cutoff = p.t - windowS
  const kept = points.filter((q) => q.t >= cutoff)
  kept.push(p)
  return kept
}

/**
 * Open the live WebSocket and reconnect after a loss (1 s, then up to 30 s).
 * Returns a function that closes it for good.
 */
export function openLive(
  onReading: (r: Reading) => void,
  onStatus: (connected: boolean) => void,
): () => void {
  let ws: WebSocket | null = null
  let delay = 1000
  let stopped = false
  let timer: ReturnType<typeof setTimeout> | undefined

  const connect = () => {
    const proto = location.protocol === 'https:' ? 'wss' : 'ws'
    ws = new WebSocket(`${proto}://${location.host}/ws/live`)
    ws.onopen = () => {
      delay = 1000
      onStatus(true)
    }
    ws.onmessage = (ev) => onReading(JSON.parse(ev.data as string) as Reading)
    ws.onclose = () => {
      onStatus(false)
      if (!stopped) {
        timer = setTimeout(connect, delay)
        delay = Math.min(delay * 2, 30000)
      }
    }
  }
  connect()
  return () => {
    stopped = true
    clearTimeout(timer)
    ws?.close()
  }
}
