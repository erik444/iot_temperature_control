// Shapes of the backend responses (webapp/backend/app.py).

export interface Reading {
  ts: number // Unix time in seconds
  node: string
  temperature_c: number
}

export interface NodeLatest {
  node: string
  ts: number
  temperature_c: number
  age_s: number
}

export interface RawPoint {
  ts: number
  temperature_c: number
}

export interface MinutePoint {
  minute: number
  avg: number
  min: number
  max: number
}

export interface Health {
  status: string
  mqtt_connected: boolean
  messages_received: number
  messages_rejected: number
  uptime_s: number
  raw_rows: number
  minute_rows: number
}

/** One point of a chart line: time in seconds and value in degrees C. */
export interface Point {
  t: number
  v: number
}

export interface Series {
  node: string
  points: Point[]
}

export type Range = 'hour' | 'week'
