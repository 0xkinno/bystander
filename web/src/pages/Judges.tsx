import { Link } from 'react-router-dom'
import { Label } from '../components/Ui'

const REPO = 'https://github.com/0xkinno/bystander/blob/main'

const QNX_USE = [
  ['Security policy, enforced by the kernel', 'qnx/image/bystander.secpol', 'With file permissions opened, a forged call reaches the desk'],
  ['Service launcher in the boot image', 'qnx/image/slm-bystander.xml', 'The call does not come back when the system disk does not'],
  ['Resource manager and message passing', 'qnx/common/rm.c', 'No single owner for the trigger and incident files'],
  ['High availability manager client', 'qnx/ecalld/ecalld.c', 'A hung call service is never restarted'],
  ['Raw block journal with fsync', 'qnx/ecalld/ecalld.c', 'A reset erases the call'],
  ['Kernel trace user events', 'qnx/ecalld/ecalld.c', 'The order of events cannot be checked from the kernel log'],
  ['Real-time priority for the sensor path', 'qnx/rcmsim/rcmsim.c', 'Load can delay the crash pulse'],
  ['Hostile neighbour for the confinement tests', 'qnx/ivisim/ivisim.c', 'Refusals are claimed but never attempted'],
]

export default function Judges({ onTour }: { onTour: () => void }) {
  return (
    <div className="wrap section first">
      <Label>For judges</Label>
      <h1 className="page">Three ways in</h1>
      <div className="promises">
        <article className="card glow"><h2 className="h3">60 seconds</h2><ol><li><button className="linkbtn" onClick={onTour}>Watch the call</button>, the guided tour.</li><li>See one crash become one incident across a reset.</li><li>Or watch the <a href="https://youtu.be/TZe-fPY598Q">2:50 demo video</a>.</li></ol></article>
        <article className="card glow"><h2 className="h3">3 minutes</h2><ol><li>Open the <Link to="/lab">Crash lab</Link>.</li><li>Drag the reset anywhere on the time axis.</li><li>Switch the journal off and watch the call disappear.</li><li>Set the reset to 0 ms to see the case this design cannot save.</li></ol></article>
        <article className="card glow"><h2 className="h3">10 minutes</h2><ol><li>Clone the repository.</li><li>Run the core tests on any computer; no QNX licence needed.</li><li>Read <a href={`${REPO}/core/src/journal.c`}>journal.c</a>, then <a href={`${REPO}/core/src/fsm.c`}>fsm.c</a>.</li></ol></article>
      </div>
      <h2>Where the QNX work is</h2>
      <div className="tablewrap" tabIndex={0} role="region" aria-label="QNX use">
        <table>
          <thead><tr><th>QNX feature</th><th>File</th><th>What breaks without it</th></tr></thead>
          <tbody>
            {QNX_USE.map(([a, f, b]) => <tr key={a}><th scope="row">{a}</th><td><a href={`${REPO}/${f}`}>{f}</a></td><td>{b}</td></tr>)}
          </tbody>
        </table>
      </div>
      <p className="dim">Compiled for and run on a QNX 8.0 guest under software emulation; results are on the <Link to="/evidence">Evidence page</Link>.</p>
    </div>
  )
}
