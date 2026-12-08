import { render, screen } from '@testing-library/react'
import { describe, expect, it } from 'vitest'
import { TemperatureChart } from './TemperatureChart'

const now = 1_800_000_000

describe('TemperatureChart', () => {
  it('shows a message when there is no data', () => {
    render(<TemperatureChart series={[]} windowS={3600} now={now} gapS={10} />)
    expect(screen.getByText(/No readings/)).toBeInTheDocument()
  })

  it('draws a legend and an end label for each node', () => {
    const series = [
      { node: 'esp32-sensor-node', points: [{ t: now - 60, v: 21 }, { t: now - 59, v: 21.2 }] },
      { node: 'pi2-sensor-node', points: [{ t: now - 60, v: 23 }, { t: now - 59, v: 23.1 }] },
    ]
    const { container } = render(<TemperatureChart series={series} windowS={3600} now={now} gapS={10} />)
    expect(screen.getByLabelText('Legend')).toHaveTextContent('ESP32')
    expect(screen.getByText('ESP32 21.2°')).toBeInTheDocument()
    expect(screen.getByText('Pi2 23.1°')).toBeInTheDocument()
    expect(container.querySelectorAll('polyline')).toHaveLength(2)
  })
})
