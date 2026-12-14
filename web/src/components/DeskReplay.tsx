import { useEffect, useState } from 'react'
import { familyName, run, stamp, type CrashRecord, type LabResult, type RunOptions } from '../lib/core'
import { PulseChart } from './PulseChart'
import { Timeline } from './Timeline'
import { RoadMap } from './RoadMap'
import { Handover } from './IncidentSheet'

type Fault = { id: string; label: string; after?: number; deskUp?: number }
export const FAULTS: Fault[] = [
  { id: 'H1', label: 'Reset before anything is sent', after: 10 },
  { id: 'H0', label: 'No fault' },
  { id: 'H2', label: 'Reset while the answer is in flight', after: 280 },
  { id: 'H3', label: 'Reset after delivery', after: 900 },
  { id: 'H4', label: 'Desk unreachable for 4 s', deskUp: 4000 },
]

const NOT_MEASURED = 'not measured, reset cut the pulse'
export const IMPLAUSIBLE = 'sensor data implausible, not reported'

export const impactName = ['Unknown', 'None', 'Front', 'Rear', 'Driver side (near side)', 'Passenger side (far side)', 'Other']

export async function replay(record: CrashRecord, fault: string, journal: boolean, askMs?: number) {
  const base = await run(record)
  const f = FAULTS.find((x) => x.id === fault) ?? FAULTS[0]
  const o: RunOptions = { journal, askMs }
  if (f.after !== undefined) o.resetMs = base.trigger_ms + f.after
  if (f.deskUp !== undefined) o.deskUpMs = f.deskUp
  return { result: await run(record, o), resetMs: o.resetMs }
}

// Plays the simulated run one event at a time so the order can be followed.
function useClock(result: LabResult | null, nonce: number) {
  const [t, setT] = useState(-50)
  useEffect(() => {
    if (!result) return
    const last = Math.max(0, ...result.events.map((e) => e.t)) + 100
    const asked = result.events.some((e) => e.what === 'asked_for_new_data')
    if (asked || matchMedia('(prefers-reduced-motion: reduce)').matches) { setT(last); return }
    let i = 0
    setT(-50)
    const id = setInterval(() => {
      const e = result.events[i++]
      if (!e) { setT(last); clearInterval(id); return }
      setT(e.t)
    }, 650)
    return () => clearInterval(id)
  }, [result, nonce])
  return t
}

export function DeskReplay({ record, fault, journal, compact = false }: { record: CrashRecord; fault: string; journal: boolean; compact?: boolean }) {
  const [data, setData] = useState<{ result: LabResult; resetMs?: number } | null>(null)
  const [error, setError] = useState('')
  const [askMs, setAsk] = useState<number>()
  const [nonce, setNonce] = useState(0)
  useEffect(() => { setAsk(undefined) }, [record.test, fault, journal])
  useEffect(() => {
    let live = true
    setError('')
    replay(record, fault, journal, askMs).then((d) => live && setData(d), (e) => live && setError(String(e)))
    return () => { live = false }
  }, [record, fault, journal, askMs])
  const t = useClock(data?.result ?? null, nonce)

  if (error) return <p className="alarmbox" role="alert">The replay could not run: {error}</p>
  if (!data) return <div className="panel night loading"><p className="mono">Running the recorded crash…</p></div>
  const r = data.result
  const seen = r.events.filter((e) => e.t <= t)
  const has = (w: string) => seen.some((e) => e.what === w)
  const open = has('incident_opened')
  const lost = !r.incidents && has('booted')
  const state = has('delivered') ? 'Delivered' : lost ? 'Call lost' : has('reset') && !has('booted') ? 'Car restarting' : has('invite_sent') ? 'Calling' : has('journalled') ? 'Written down' : has('trigger') ? 'Crash detected' : 'Armed'
  const attempts = seen.filter((e) => e.what === 'invite_sent').length
  const m = r.msd

  return (
    <div className={compact ? 'desk compact' : 'desk'}>
      <div className="desk-map panel night">
        <RoadMap open={open} compact={compact} />
        <p className="mapnote mono">Stand-in position, County Mayo. Not a recording.</p>
      </div>
      <div className="desk-card panel night" aria-live="polite">
        <div className="row between">
          <span className={`chip state-${state.replace(/ /g, '-')}`}><i />{state}</span>
          <span className="mono dim">{stamp(Math.max(0, t))}</span>
        </div>
        {open && m ? (
          <>
            <h3>{m.automatic ? 'Automatic' : 'Manual'} eCall</h3>
            <p className="mono id">{r.events.find((e) => e.what === 'journalled')?.detail}</p>
            <dl>
              <div><dt>Position</dt><dd>{m.latitude.toFixed(4)} N {Math.abs(m.longitude).toFixed(4)} W</dd></div>
              <div><dt>Heading</dt><dd><span className="arrow" style={{ transform: `rotate(${m.heading}deg)` }}>↑</span> {m.heading}°</dd></div>
              <div><dt>VIN</dt><dd>{m.vin}</dd></div>
              <div><dt>Occupants</dt><dd>{m.passengers} reported</dd></div>
              <div><dt>Impact</dt><dd>{impactName[m.impact] ?? m.impact}</dd></div>
              <div><dt>Speed change</dt><dd>{!record.plausible ? IMPLAUSIBLE : r.injury_band ? `${Math.hypot(r.dvx_kmh, r.dvy_kmh).toFixed(1)} km/h` : NOT_MEASURED}</dd></div>
              <div><dt>Serious injury</dt><dd>{!record.plausible ? IMPLAUSIBLE : r.injury_band ? `${r.injury_band.replace('serious injury ', '')} (${(100 * r.injury_probability).toFixed(0)}%)` : NOT_MEASURED}</dd></div>
              <div><dt>Attempts · message</dt><dd>{attempts} · no. {has('new_msd_received') ? m.message_id : 1}</dd></div>
            </dl>
            {!compact && (
              <>
              <div className="actions">
                <button className="btn ghost-night" disabled={askMs !== undefined || !has('delivered')} onClick={() => setAsk(1500)}>
                  {askMs === undefined ? 'Request new data' : 'New data requested'}
                </button>
              </div>
              <Handover key={`${record.test}-${fault}-${journal}`} data={{
                incident: r.events.find((e) => e.what === 'journalled')?.detail ?? '', kind: `${m.automatic ? 'Automatic' : 'Manual'} eCall`,
                position: `${m.latitude.toFixed(4)} N ${Math.abs(m.longitude).toFixed(4)} W`, heading: `${m.heading} degrees`,
                vehicle: `${m.vin}, passenger car`, occupants: `${m.passengers} reported`, impact: impactName[m.impact] ?? String(m.impact),
                speedChange: !record.plausible ? IMPLAUSIBLE : r.injury_band ? `${Math.hypot(r.dvx_kmh, r.dvy_kmh).toFixed(1)} km/h` : NOT_MEASURED,
                injury: !record.plausible ? IMPLAUSIBLE : r.injury_band ? `${r.injury_band.replace('serious injury ', '')} (${(100 * r.injury_probability).toFixed(0)}%)` : NOT_MEASURED,
                attempts: String(attempts), source: `Computer simulation of the same C core, NHTSA test ${record.test}`,
              }} />
              </>
            )}
          </>
        ) : (
          <div className="empty">
            <h3>{lost ? 'No incident reached the desk' : 'No incident yet'}</h3>
            <p>{lost ? 'The journal was off. The restart erased the only copy of the call, so nothing was sent.' : 'The desk is waiting. Nothing has arrived from the car.'}</p>
          </div>
        )}
      </div>
      {!compact && (
        <div className="panel night span2">
          <h2 className="small">Crash pulse, {familyName[record.family]} test {record.test}</h2>
          <PulseChart record={record} triggerMs={r.trigger_ms} resetMs={data.resetMs} />
        </div>
      )}
      <div className="panel night span2">
        <div className="row between"><h2 className="small">What happened</h2><button className="linkbtn" onClick={() => { setAsk(undefined); setNonce((n) => n + 1) }}>Replay</button></div>
        <Timeline events={r.events} upTo={t} />
        {!compact && <p className="dim note">Produced in your browser by the same C code the car runs, with a simulated car, network and desk. Times are simulated and are not QNX measurements. {record.plausible && <>MSD: <code className="wrap-any">{r.msd_hex}</code></>}</p>}
      </div>
    </div>
  )
}
