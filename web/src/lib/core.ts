// The same C sources as the QNX guest (core/src), compiled to WebAssembly.
import records from '../data/records.json'
import facts from '../data/facts.json'
import trackCsv from '../data/track.csv?raw'

export { records, facts }
export type CrashRecord = (typeof records)[number]

export const track: [number, number][] = trackCsv
  .split('\n')
  .filter((l) => l && !l.startsWith('#'))
  .map((l) => l.split(',').slice(0, 2).map(Number) as [number, number])

export type LabEvent = { t: number; who: 'car' | 'desk'; what: string; detail: string }
export type LabResult = {
  events: LabEvent[]
  incidents: number
  attempts: number
  delivered: boolean
  trigger_ms: number
  dvx_kmh: number
  dvy_kmh: number
  injury_probability: number
  injury_band: string
  msd_hex: string
  msd?: {
    message_id: number; automatic: boolean; vin: string; latitude: number; longitude: number
    heading: number; passengers: number; impact: number; timestamp: number
  }
}
export type RunOptions = { resetMs?: number; journal?: boolean; deskUpMs?: number; askMs?: number }

type Exports = {
  memory: WebAssembly.Memory
  _initialize?: () => void
  bx_lab_pulse_buffer: () => number
  bx_lab_pulse_capacity: () => number
  bx_lab_run: (ptr: number, n: number, t0: number, reset: number, journal: number, deskUp: number, ask: number) => number
}

let core: Promise<Exports> | null = null
function load(): Promise<Exports> {
  core ??= (async () => {
    const bytes = await (await fetch('/core.wasm')).arrayBuffer()
    const module = await WebAssembly.compile(bytes)
    // The library does no I/O; any system import left by the toolchain is a stub.
    const imports: Record<string, Record<string, () => number>> = {}
    for (const i of WebAssembly.Module.imports(module)) (imports[i.module] ??= {})[i.name] = () => 0
    const exports = (await WebAssembly.instantiate(module, imports)).exports as unknown as Exports
    exports._initialize?.()
    return exports
  })()
  return core
}

const pulses = new Map<number, Promise<Int16Array>>()
export function pulseOf(test: number): Promise<Int16Array> {
  let p = pulses.get(test)
  if (!p) {
    p = fetch(`/pulses/${test}.bin`).then(async (r) => {
      if (!r.ok) throw new Error(`pulse ${test}: HTTP ${r.status}`)
      return new Int16Array(await r.arrayBuffer())
    })
    pulses.set(test, p)
  }
  return p
}

export async function run(record: CrashRecord, o: RunOptions = {}): Promise<LabResult> {
  const [c, pulse] = await Promise.all([load(), pulseOf(record.test)])
  const n = Math.min(pulse.length / 2, c.bx_lab_pulse_capacity())
  const ptr = c.bx_lab_pulse_buffer()
  new Int16Array(c.memory.buffer, ptr, n * 2).set(pulse.subarray(0, n * 2))
  const out = c.bx_lab_run(ptr, n, record.t0, o.resetMs ?? -1, o.journal === false ? 0 : 1, o.deskUpMs ?? -1000, o.askMs ?? -1)
  const mem = new Uint8Array(c.memory.buffer, out)
  return JSON.parse(new TextDecoder().decode(mem.subarray(0, mem.indexOf(0)))) as LabResult
}

export const familyName: Record<string, string> = {
  frontal: 'Frontal', offset: 'Offset', side_barrier: 'Side', side_pole: 'Side, pole', rear: 'Rear',
}

export const recordLabel = (r: CrashRecord) =>
  `${familyName[r.family] ?? r.family} · ${r.make} ${r.model} · NHTSA ${r.test}`

export const eventText: Record<string, string> = {
  trigger: 'Crash detected',
  journalled: 'Call written to the journal',
  incident_updated: 'Incident updated',
  invite_sent: 'Call sent (SIP INVITE with MSD)',
  invite_send_failed: 'Send failed',
  incident_opened: 'Desk opens one incident',
  same_incident_again: 'Desk matches it to the same incident',
  unreachable: 'Desk unreachable',
  delivered: 'Desk acknowledges the data',
  reset: 'Computer resets, memory lost',
  booted: 'Call service starts from the boot image',
  resumed: 'Open incident found in the journal',
  armed: 'Armed',
  closed: 'Incident closed',
  asked_for_new_data: 'Call-taker asks for new data',
  new_msd_sent: 'Car sends fresh data',
  new_msd_received: 'Desk receives fresh data',
  not_acknowledged: 'Not acknowledged, will send again',
}

export const stamp = (t: number) => {
  const s = 7 + t / 1000
  return `01:40:${s.toFixed(3).padStart(6, '0')}`
}
