import { useEffect, useState } from 'react'
import { records, recordLabel, run, stamp, type LabResult } from '../lib/core'
import { PulseChart } from '../components/PulseChart'
import { Timeline } from '../components/Timeline'
import { IMPLAUSIBLE, impactName } from '../components/DeskReplay'
import { Label } from '../components/Ui'

export default function Lab() {
  const [test, setTest] = useState(records.find((r) => r.family === 'side_pole')?.test ?? records[0].test)
  const [reset, setReset] = useState(120)
  const [resetOn, setResetOn] = useState(true)
  const [journal, setJournal] = useState(true)
  const [desk, setDesk] = useState(0)
  const [r, setR] = useState<LabResult | null>(null)
  const [error, setError] = useState('')
  const record = records.find((x) => x.test === test)!
  useEffect(() => {
    let live = true
    run(record, { resetMs: resetOn ? reset : -1, journal, deskUpMs: desk }).then((x) => live && setR(x), (e) => live && setError(String(e)))
    return () => { live = false }
  }, [record, reset, resetOn, journal, desk])

  const before = r !== null && resetOn && (r.trigger_ms < 0 || reset <= r.trigger_ms)
  return (
    <div className="wrap section first">
      <Label>Crash lab</Label>
      <h1 className="page">Move the reset. Watch the call.</h1>
      <p className="banner">Runs the same C code as the car's call service, compiled to WebAssembly, in your browser. The car, network and desk here are simulated, so no time shown is a QNX measurement.</p>
      <div className="lab">
        <div className="card controls">
          <label>Crash recording<select value={test} onChange={(e) => setTest(Number(e.target.value))}>{records.map((x) => <option key={x.test} value={x.test}>{recordLabel(x)}</option>)}</select></label>
          <label className="check"><input type="checkbox" checked={resetOn} onChange={(e) => setResetOn(e.target.checked)} />The crash resets the computer</label>
          <label>Reset at {reset} ms after impact<input type="range" min={0} max={1200} step={5} value={reset} disabled={!resetOn} onChange={(e) => setReset(Number(e.target.value))} /></label>
          <label className="check"><input type="checkbox" checked={journal} onChange={(e) => setJournal(e.target.checked)} />Write the call to the journal</label>
          <label>Desk unreachable for {(desk / 1000).toFixed(1)} s<input type="range" min={0} max={6000} step={500} value={desk} onChange={(e) => setDesk(Number(e.target.value))} /></label>
        </div>
        <div className="verdict-col">
          {error && <p className="alarmbox" role="alert">The lab could not run: {error}</p>}
          {r && (
            <div className={`verdict ${r.incidents === 1 ? 'good' : 'bad'}`} role="status">
              <p className="big">{r.incidents === 1 ? 'The call got through' : r.incidents === 0 ? 'The call was lost' : `${r.incidents} incidents opened`}</p>
              <p>{r.incidents === 1
                ? `One incident at the desk after ${r.attempts} attempt${r.attempts === 1 ? '' : 's'}.`
                : before ? 'The computer reset before the trigger fired. The restarted service sees only the rest of the pulse, which was not enough to start a call. This design cannot help a reset that lands first.'
                  : journal ? 'Nothing reached the desk in the time simulated.' : 'The restart erased the only copy of the call, so nothing reached the desk.'}</p>
            </div>
          )}
          <div className="panel night"><PulseChart record={record} triggerMs={r?.trigger_ms ?? -1} resetMs={resetOn ? reset : undefined} /></div>
        </div>
      </div>
      {r && (
        <div className="lab-out">
          <div className="panel night"><h2 className="small">Timeline</h2><Timeline events={r.events} />{r.trigger_ms >= 0 && <p className="dim">Trigger at {stamp(r.trigger_ms)}.</p>}</div>
          <div className="panel night">
            <h2 className="small">The message sent (MSD)</h2>
            {r.msd ? (
              <>
                <code className="hex">{record.plausible ? r.msd_hex : IMPLAUSIBLE}</code>
                <dl>
                  <div><dt>VIN</dt><dd>{r.msd.vin}</dd></div>
                  <div><dt>Position</dt><dd>{r.msd.latitude.toFixed(4)}, {r.msd.longitude.toFixed(4)}</dd></div>
                  <div><dt>Heading</dt><dd>{r.msd.heading}°</dd></div>
                  <div><dt>Impact</dt><dd>{impactName[r.msd.impact] ?? r.msd.impact}</dd></div>
                  <div><dt>Automatic</dt><dd>{r.msd.automatic ? 'yes' : 'no'}</dd></div>
                  <div><dt>Message number</dt><dd>{r.msd.message_id}</dd></div>
                </dl>
              </>
            ) : <p>No message exists. {journal ? 'The trigger did not fire in this run.' : 'With no journal, the restart erased it.'}</p>}
          </div>
        </div>
      )}
    </div>
  )
}
