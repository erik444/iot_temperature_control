// Color follows the node, never its position in a list.
// Known nodes get fixed slots. Other nodes get the next free slot.
const FIXED: Record<string, number> = {
  'esp32-sensor-node': 1,
  'pi2-sensor-node': 2,
}
const MAX_SLOT = 3

const extra = new Map<string, number>()

export function seriesColor(node: string): string {
  let slot = FIXED[node]
  if (slot === undefined) {
    slot = extra.get(node) ?? Math.min(MAX_SLOT, 3 + extra.size)
    extra.set(node, slot)
  }
  return `var(--series-${slot})`
}

/** Short names for labels. */
export function nodeLabel(node: string): string {
  if (node === 'esp32-sensor-node') return 'ESP32'
  if (node === 'pi2-sensor-node') return 'Pi2'
  return node
}
