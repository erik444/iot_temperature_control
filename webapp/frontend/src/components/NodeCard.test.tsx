import { render, screen } from '@testing-library/react'
import { describe, expect, it } from 'vitest'
import { NodeCard } from './NodeCard'

const latest = { node: 'esp32-sensor-node', ts: 1000, temperature_c: 21.456, age_s: 0 }

describe('NodeCard', () => {
  it('shows the value, the short name and the live state', () => {
    render(<NodeCard latest={latest} now={1002} />)
    expect(screen.getByText('ESP32')).toBeInTheDocument()
    expect(screen.getByText(/21\.46/)).toBeInTheDocument()
    expect(screen.getByText('Live')).toBeInTheDocument()
    expect(screen.getByText('updated 2 s ago')).toBeInTheDocument()
  })

  it('shows stale after 10 s without data, with text and not only color', () => {
    render(<NodeCard latest={latest} now={1000 + 125} />)
    expect(screen.getByText('Stale')).toBeInTheDocument()
    expect(screen.getByText('updated 2 min ago')).toBeInTheDocument()
  })
})
