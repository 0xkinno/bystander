import { useSearchParams } from 'react-router-dom'
import { records, recordLabel } from '../lib/core'
import { DeskReplay, FAULTS } from '../components/DeskReplay'
import { Label } from '../components/Ui'

export default function Desk() {
  const [q, setQ] = useSearchParams()
  const record = records.find((r) => r.test === Number(q.get('test'))) ?? records.find((r) => r.family === 'side_pole') ?? records[0]
  const fault = FAULTS.find((f) => f.id === q.get('fault'))?.id ?? 'H1'
  const journal = q.get('build') !== 'nojournal'
  const set = (k: string, v: string) => setQ((p) => { p.set(k, v); return p }, { replace: true })
  return (
    <div className="night-page">
      <div className="wrap section first">
        <Label>112 desk · replay</Label>
        <h1 className="page">The call-taker's screen</h1>
        <div className="pickers">
          <label>Crash test<select value={record.test} onChange={(e) => set('test', e.target.value)}>{records.map((r) => <option key={r.test} value={r.test}>{recordLabel(r)}</option>)}</select></label>
          <label>Fault<select value={fault} onChange={(e) => set('fault', e.target.value)}>{FAULTS.map((f) => <option key={f.id} value={f.id}>{f.id} · {f.label}</option>)}</select></label>
          <label>Build<select value={journal ? 'bystander' : 'nojournal'} onChange={(e) => set('build', e.target.value)}><option value="bystander">Bystander</option><option value="nojournal">Journal removed</option></select></label>
        </div>
        <DeskReplay record={record} fault={fault} journal={journal} />
        <p className="dim note">Recording: <a href={record.url}>NHTSA test {record.test}, raw signal file</a>. {record.title}.</p>
      </div>
    </div>
  )
}
