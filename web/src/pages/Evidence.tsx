import { facts } from '../lib/core'
import { Label } from '../components/Ui'

const REPO = 'https://github.com/0xkinno/bystander/blob/main'

export function ProofTable() {
  return (
    <>
      <div className="tablewrap" tabIndex={0} role="region" aria-label="Fault results">
        <table>
          <thead><tr><th>Case</th><th>What is done to the car</th><th>Exactly one incident</th><th>No call</th><th>Two or more</th></tr></thead>
          <tbody>
            {Object.entries(facts.host.rows).map(([id, row]) => (
              <tr key={id} className={id.startsWith('A') ? 'ablation' : ''}>
                <th scope="row">{id}</th><td>{row.description}</td>
                <td className="num">{row.exactly_one_incident}/{row.runs}</td><td className="num">{row.no_incident}</td><td className="num">{row.two_or_more}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      <p className="dim">Computer build of the core code with a simulated car, network and desk. Not a QNX run.</p>
    </>
  )
}

const IMAGE_TEXT: Record<string, string> = {
  boot: 'Bystander image: call service in the boot image, journal on',
  nojournal: 'Journal removed (same image otherwise)',
  conventional: 'Ordinary layout: programs on the system disk, no journal, no priority cap',
}

function QnxTables() {
  const q = facts.qnx
  return (
    <>
      <p>{q.runs} runs on a QNX 8.0 guest under software emulation, each in a fresh emulator. The pass rules were <a href={`${REPO}/docs/PREREG.md`}>written down before the first run</a>. Void runs: {q.void}. Void at first and run again: {q.run_again_after_void}. No QNX timing is published.</p>
      {Object.entries(IMAGE_TEXT).map(([image, title]) => (
        <div key={image}>
          <h3 className="h3" style={{ marginTop: '2rem' }}>{title}</h3>
          <div className="tablewrap" tabIndex={0} role="region" aria-label={title}>
            <table>
              <thead><tr><th>Row</th><th>What is done</th><th>Passed</th></tr></thead>
              <tbody>
                {q.rows.filter((r) => r.image === image).map((r) => (
                  <tr key={r.row} className={r.passed < r.runs ? 'ablation' : ''}>
                    <th scope="row">{r.row}</th><td>{r.description}</td><td className="num">{r.passed}/{r.runs}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>
      ))}
      <p className="dim">The ordinary layout also has no journal, so its failures show what the journal does, not what the boot image does.</p>
    </>
  )
}

export default function Evidence() {
  const n = facts.noncrash
  return (
    <div className="wrap section first">
      <Label>Evidence</Label>
      <h1 className="page">What has been run, and what has not</h1>
      <p className="lede">The numbers on this site are generated from result files in the repository.</p>

      <h2>Faults on QNX</h2>
      <QnxTables />

      <h2>Faults on a computer</h2>
      <ProofTable />

      <h2>It should not call, and did not</h2>
      <div className="stats three">
        <div className="stat glow"><p className="big">{n.recorded_events_that_called}<small>/{n.recorded_events}</small></p><p>recorded driving events (braking, turning, potholes) that started a call</p></div>
        <div className="stat glow"><p className="big">{n.driving_calls}</p><p>calls over {n.driving_minutes} minutes of recorded driving. The hardest moment reached {n.hardest_peak_kmh} km/h within 150 ms; the trigger needs 8</p></div>
        <div className="stat glow"><p className="big">{n.synthetic_events_that_called}<small>/{n.synthetic_events}</small></p><p>generated jolts, such as a dropped phone or a door slam, that started a call</p></div>
      </div>
      <p>Driving data: <a href="https://zenodo.org/records/6570972">Driving Events Dataset, CC BY 4.0</a>. The generated jolts are labelled as generated.</p>

      <h2>Crash recordings</h2>
      <p>{facts.crash_records} recordings from the <a href="https://www.nhtsa.gov/research-data">NHTSA Vehicle Crash Test Database</a>, each from an accelerometer on a real car: {Object.entries(facts.crash_families).map(([k, v]) => `${v} ${k.replace('_', ' ')}`).join(', ')}. No rear-impact tests are included, because the rear tests checked carry no usable accelerometer signal.</p>

      <h2>Not shown</h2>
      <ul className="plain">
        <li>No run on vehicle hardware, with a real modem or against a real emergency centre.</li>
        <li>No kernel security policy is enabled. The forged calls in F11 are refused by file permissions.</li>
        <li>The injury estimate uses published coefficients (Kononen, Flannagan and Wang, 2011) and has not been checked against held-out crash data here.</li>
      </ul>

      <h2>Raw files</h2>
      <ul className="plain">
        {['evidence/counted-1', 'docs/PREREG.md', 'docs/results/host_matrix.json', 'docs/results/noncrash.json', 'data/nhtsa/manifest.json', 'docs/FACTS.json'].map((f) => <li key={f}><a href={`${REPO}/${f}`}>{f}</a></li>)}
      </ul>
    </div>
  )
}
