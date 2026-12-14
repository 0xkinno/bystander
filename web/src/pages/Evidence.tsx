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

type Campaign = {
  runs: number; void: number; run_again_after_void: number
  rows: { image: string; row: string; description: string; runs: number; passed: number }[]
  forgery?: Record<string, { said: string[]; kernel: string[]; incidents_at_desk: number }>
}
const second = (facts as unknown as { qnx2: Campaign | null }).qnx2

const IMAGE_TEXT: Record<string, string> = {
  boot: 'Bystander image: call service in the boot image, journal on',
  nojournal: 'Journal removed (same image otherwise)',
  conventional: 'Ordinary layout: programs on the system disk, no journal, no priority cap',
  'boot-secure': 'Bystander: boot image, journal, security policy enforced',
  'conventional-journal': 'Ordinary layout with the same journal and policy: programs start from the system disk',
  'boot-secure-open': 'Forgery test: paths world writable, policy enforced',
  'boot-nopolicy-open': 'Forgery test without the policy (expected to fail)',
}

function Tables({ q }: { q: Campaign }) {
  return (
    <>
      {Object.entries(IMAGE_TEXT).filter(([image]) => q.rows.some((r) => r.image === image)).map(([image, title]) => (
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
    </>
  )
}

function Refusal({ forgery }: { forgery: NonNullable<Campaign['forgery']> }) {
  const cases = [['boot-secure-open', 'With the security policy'], ['boot-nopolicy-open', 'Without it']] as const
  return (
    <>
      <h2>Kernel refusal</h2>
      <p>The infotainment user tries to forge a call 100 times at the modem and 100 times at the call service. Both paths were made world writable, so file permissions allow it. Only the policy differs between these two images.</p>
      <div className="promises two">
        {cases.filter(([image]) => forgery[image]).map(([image, title]) => (
          <article key={image} className="card">
            <h3 className="h3">{title}</h3>
            <pre className="console" tabIndex={0}>{forgery[image].said.join('\n')}</pre>
            {forgery[image].kernel.length > 0 && (
              <>
                <p className="dim">The kernel's own record of the refusals:</p>
                <pre className="console" tabIndex={0}>{forgery[image].kernel.join('\n')}</pre>
              </>
            )}
            <p>{forgery[image].incidents_at_desk === 0 ? 'Nothing reached the desk.' : 'A forged incident reached the desk.'}</p>
          </article>
        ))}
      </div>
    </>
  )
}

function QnxTables() {
  const q = facts.qnx as Campaign
  return (
    <>
      <p>Runs on a QNX 8.0 guest under software emulation, each in a fresh emulator. The pass rules were <a href={`${REPO}/docs/PREREG.md`}>written down before each campaign's first run</a>. No QNX timing is published.</p>
      {second && (
        <>
          <p><b>Second campaign:</b> {second.runs} runs. Void runs: {second.void}. Void at first and run again: {second.run_again_after_void}.</p>
          <Tables q={second} />
        </>
      )}
      <p style={{ marginTop: '2rem' }}><b>First campaign:</b> {q.runs} runs. Void runs: {q.void}. Void at first and run again: {q.run_again_after_void}. No image in it enabled a security policy, and its ordinary layout also had no journal.</p>
      <Tables q={q} />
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

      {second?.forgery && <Refusal forgery={second.forgery} />}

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
        {!second && <li>The recorded campaign did not enforce a security policy. Its forged calls were refused by file permissions.</li>}
        <li>The injury estimate uses published coefficients (Kononen, Flannagan and Wang, 2011) and has not been checked against held-out crash data here.</li>
      </ul>

      <h2>Raw files</h2>
      <ul className="plain">
        {[...(second ? ['evidence/counted-2'] : []), 'evidence/counted-1', 'docs/PREREG.md', 'docs/results/host_matrix.json', 'docs/results/noncrash.json', 'data/nhtsa/manifest.json', 'docs/FACTS.json'].map((f) => <li key={f}><a href={`${REPO}/${f}`}>{f}</a></li>)}
      </ul>
    </div>
  )
}
