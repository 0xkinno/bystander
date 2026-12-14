import { useSearchParams } from 'react-router-dom'
import { records, recordLabel } from '../lib/core'
import { DeskReplay, FAULTS } from '../components/DeskReplay'
import { GuestReplay, guestRuns, runId, runLabel } from '../components/GuestReplay'
import { Label } from '../components/Ui'

export default function Desk() {
  const [q, setQ] = useSearchParams()
  const set = (k: string, v: string) => setQ((p) => { p.set(k, v); return p }, { replace: true })
  const source = q.get('source') === 'sim' || q.has('fault') || !guestRuns.length ? 'sim' : 'qnx'
  const fallback = guestRuns.find((r) => r.row === 'F3' && r.image.startsWith('boot') && r.image !== 'boot-nopolicy') ?? guestRuns[0]
  const run = guestRuns.find((r) => runId(r) === q.get('run')) ?? fallback
  const record = records.find((r) => r.test === Number(q.get('test'))) ?? records.find((r) => r.family === 'side_pole') ?? records[0]
  const fault = FAULTS.find((f) => f.id === q.get('fault'))?.id ?? 'H1'
  const journal = q.get('build') !== 'nojournal'
  const shown = source === 'sim' ? record : records.find((r) => r.test === run.record) ?? record
  return (
    <div className="night-page">
      <div className="wrap section first">
        <Label>112 desk · replay</Label>
        <h1 className="page">The call-taker's screen</h1>
        <div className="pickers">
          <label>Source<select value={source} onChange={(e) => setQ(e.target.value === 'sim' ? { source: 'sim' } : {}, { replace: true })}>
            {guestRuns.length > 0 && <option value="qnx">Recorded on QNX 8.0</option>}
            <option value="sim">Computer simulation of the same C core</option>
          </select></label>
          {source === 'qnx' ? (
            <label className="span-rest">Recorded run<select value={runId(run)} onChange={(e) => set('run', e.target.value)}>{guestRuns.map((r) => <option key={runId(r)} value={runId(r)}>{runLabel(r)}</option>)}</select></label>
          ) : (
            <>
              <label>Crash test<select value={record.test} onChange={(e) => set('test', e.target.value)}>{records.map((r) => <option key={r.test} value={r.test}>{recordLabel(r)}</option>)}</select></label>
              <label>Fault<select value={fault} onChange={(e) => set('fault', e.target.value)}>{FAULTS.map((f) => <option key={f.id} value={f.id}>{f.id} · {f.label}</option>)}</select></label>
              <label>Build<select value={journal ? 'bystander' : 'nojournal'} onChange={(e) => set('build', e.target.value)}><option value="bystander">Bystander</option><option value="nojournal">Journal removed</option></select></label>
            </>
          )}
        </div>
        {source === 'qnx' ? <GuestReplay key={runId(run)} run={run} /> : <DeskReplay record={record} fault={fault} journal={journal} />}
        <p className="dim note">Crash recording: <a href={shown.url}>NHTSA test {shown.test}, raw signal file</a>. {shown.title}.</p>
      </div>
    </div>
  )
}
