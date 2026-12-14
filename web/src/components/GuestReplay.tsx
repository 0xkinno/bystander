import { useEffect, useState } from 'react'
import data from '../data/guest-runs.json'
import { records } from '../lib/core'
import { RoadMap } from './RoadMap'
import { Handover } from './IncidentSheet'
import { IMPLAUSIBLE, impactName } from './DeskReplay'

export type GuestRun = (typeof data)[number]
export const guestRuns: GuestRun[] = data

const ROW: Record<string, string> = {
  F0: 'No fault', F1: 'Infotainment saturates the processors', F2: 'Infotainment asks for a top priority',
  F3: 'Reset right after the journal write', F4: 'Reset while the desk has not answered', F5: 'Power off and on',
  F6: 'Call service killed', F7: 'Call service hung', F8: 'Desk unreachable for 20 s', F9: 'Call-taker asks for new data',
  F10: 'Damaged sensor data', F11: 'Forged calls from infotainment', F13: 'Second impact', F14: 'Manual SOS button',
  F15: 'System disk missing after the reset', F16: 'Infotainment start-up hangs after the reset',
  F6k: 'Killed with the INVITE out and unanswered', F4k: 'Reset with the INVITE out and unanswered',
  I1: 'A third-party SIP server answers',
}
const IMAGE: Record<string, string> = {
  boot: 'Bystander (boot image)', 'boot-secure': 'Bystander (boot image, security policy)',
  'boot-nopolicy': 'Boot image, no security policy', nojournal: 'Journal removed',
  conventional: 'Ordinary layout, no journal', 'conventional-journal': 'Ordinary layout with journal',
}
export const runId = (r: GuestRun) => `${r.set}/${r.name}`
export const runLabel = (r: GuestRun) => `${r.row} · ${ROW[r.row] ?? r.row} · ${IMAGE[r.image] ?? r.image}`

// Plays the recorded lines in order. The pace is for reading: the evidence keeps no times.
function useSteps(total: number, key: string, nonce: number) {
  const [n, setN] = useState(0)
  useEffect(() => {
    if (matchMedia('(prefers-reduced-motion: reduce)').matches) { setN(total); return }
    setN(0)
    let i = 0
    const id = setInterval(() => { setN(++i); if (i >= total) clearInterval(id) }, 520)
    return () => clearInterval(id)
  }, [total, key, nonce])
  return n
}

export function GuestReplay({ run }: { run: GuestRun }) {
  const [nonce, setNonce] = useState(0)
  const shown = useSteps(run.lines.length, runId(run), nonce)
  const record = records.find((r) => r.test === run.record)
  const plausible = record?.plausible !== false
  const lines = run.lines.slice(0, shown)
  const said = lines.join('\n')
  const tries = [...said.matchAll(/invite_(?:sent|send_failed) attempt (\d+)/g)].map((m) => Number(m[1]))
  const sent = [...said.matchAll(/invite_sent attempt (\d+)/g)].map((m) => Number(m[1]))
  const done = shown >= run.lines.length
  // A desk line appears once the car's matching INVITE has been printed, or at the end.
  const desk = run.desk.filter((e) => done || (e.cseq && sent.includes(parseInt(e.cseq, 10))))
  const latest = [...desk].reverse().find((e) => e.msd)
  const m = latest?.msd
  const last = lines.filter((l) => l !== null).pop() ?? ''
  const resetAt = lines.lastIndexOf(null)
  const after = resetAt >= 0 ? lines.slice(resetAt).join('\n') : ''
  const state = said.includes('ecalld: delivered') ? 'Delivered'
    : resetAt >= 0 && !/ecalld: (resumed|armed)/.test(after) ? 'Car restarting'
    : done && !desk.length && said.includes('journalled') ? 'Call lost'
    : tries.length ? 'Calling' : said.includes('journalled') ? 'Written down' : last ? 'Armed' : 'Starting'
  const incident = m ? desk[0].incident : ''
  const oad = m?.triggering_incident
  const speed = !plausible ? IMPLAUSIBLE : oad ? `${Math.hypot(oad.delta_vx_kmh, oad.delta_vy_kmh).toFixed(1)} km/h` : 'not in this message'
  const injuryLine = /injury:\s+(.*)/.exec(run.incidentText)?.[1]
  const injury = !plausible ? IMPLAUSIBLE : injuryLine ?? 'not recorded in this run'
  const impact = oad ? impactName[['unknown', 'none', 'front', 'rear', 'driverSide', 'nonDriverSide', 'other'].indexOf(String(oad.impact))] ?? String(oad.impact) : 'not in this message'
  const status = run.status.split('\n').filter((l) => plausible || !l.startsWith('delta-v')).join('\n')
  const position = m ? `${m.latitude.toFixed(4)} N ${Math.abs(m.longitude).toFixed(4)} W` : ''

  return (
    <div className="desk">
      <div className="desk-map panel night">
        <RoadMap open={!!m} compact={false} />
        <p className="mapnote mono">Stand-in position, County Mayo. Not a recording.</p>
      </div>
      <div className="desk-card panel night" aria-live="polite">
        <div className="row between">
          <span className={`chip state-${state.replace(/ /g, '-')}`}><i />{state}</span>
          <span className="mono dim">{run.verdict} at the desk</span>
        </div>
        {m ? (
          <>
            <h3>{m.automatic ? 'Automatic' : 'Manual'} eCall</h3>
            <p className="mono id">{incident}</p>
            <dl>
              <div><dt>Position</dt><dd>{position}</dd></div>
              <div><dt>Heading</dt><dd>{m.heading_deg ?? 'unknown'}°</dd></div>
              <div><dt>VIN</dt><dd>{m.vin}</dd></div>
              <div><dt>Occupants</dt><dd>{m.passengers} reported</dd></div>
              <div><dt>Impact</dt><dd>{impact}</dd></div>
              <div><dt>Speed change</dt><dd>{speed}</dd></div>
              <div><dt>Serious injury</dt><dd>{injury}</dd></div>
              <div><dt>Attempts · message</dt><dd>{Math.max(...tries, 1)} · no. {m.message_id}</dd></div>
            </dl>
            <Handover key={runId(run)} data={{
              incident, kind: `${m.automatic ? 'Automatic' : 'Manual'} eCall`, position, heading: `${m.heading_deg ?? 'unknown'} degrees`,
              vehicle: `${m.vin}, passenger car`, occupants: `${m.passengers} reported`, impact, speedChange: speed, injury,
              attempts: String(Math.max(...tries, 1)), source: `Recorded QNX 8.0 guest run, evidence/${runId(run)}`,
            }} />
          </>
        ) : (
          <div className="empty">
            <h3>{state === 'Call lost' ? 'No incident reached the desk' : 'No incident yet'}</h3>
            <p>{state === 'Call lost' ? 'This build lost its only copy of the call in the restart, so nothing was sent.' : 'The desk is waiting. Nothing has arrived from the car.'}</p>
          </div>
        )}
      </div>
      <div className="panel night span2">
        <div className="row between"><h2 className="small">Guest console</h2><button type="button" className="linkbtn" onClick={() => setNonce((n) => n + 1)}>Replay</button></div>
        <Console lines={lines} />
        <p className="dim note">Replay of a recorded QNX 8.0 guest run, <code className="wrap-any">evidence/{runId(run)}</code>. Console and desk lines as recorded; boot noise is left out and the pace is chosen for reading.</p>
      </div>
      {done && status && (
        <div className="panel night span2">
          <h2 className="small">cat /dev/ecall/status, at the end of the run</h2>
          <pre className="console" tabIndex={0}>{status}</pre>
        </div>
      )}
    </div>
  )
}

function Console({ lines }: { lines: (string | null)[] }) {
  return (
    <pre className="console tall" tabIndex={0} aria-label="Guest console" ref={(el) => { if (el) el.scrollTop = el.scrollHeight }}>
      {lines.map((l, i) => l === null
        ? <span key={i} className="mark">the test harness reset the machine here{'\n'}</span>
        : <span key={i} className={l.startsWith('ecalld:') || l.startsWith('bxhold:') ? 'ours' : undefined}>{l}{'\n'}</span>)}
    </pre>
  )
}
