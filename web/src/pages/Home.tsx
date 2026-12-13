import { Link } from 'react-router-dom'
import { facts, records } from '../lib/core'
import { HeroScene } from '../components/HeroScene'
import { DeskReplay } from '../components/DeskReplay'
import { Label, Reveal, Ticker } from '../components/Ui'
import { ProofTable } from './Evidence'

const sidePole = records.find((r) => r.family === 'side_pole') ?? records[0]

const MOMENT = [
  { time: '01:40:07.000', title: 'Impact', text: 'A side strike against a pole. The crash trigger sees the speed change and fires.', art: 'M8 44h30l8-22 8 34 8-48 8 46 8-10h34' },
  { time: '01:40:07.030', title: 'Written down', text: 'Before a single packet leaves, the whole call is committed to a two-slot journal on disk.', art: 'M26 8h44l16 16v40H26zM70 8v16h16M38 34h36M38 46h36M38 56h22' },
  { time: 'After the reset', title: 'Sent again', text: 'The service starts from the boot image, reads the journal and finishes the same call.', art: 'M80 36a28 28 0 1 1-10-22M70 2v13H57M44 36l9 9 16-18' },
]

const PROMISES = [
  ['1', 'Written before it is made', 'The data a rescuer needs is on disk before the first attempt. A reset at any instant leaves either the old call or the new one, never half of one.'],
  ['2', 'First back after a reset', 'The call service lives in the QNX boot image. It does not wait for the screen, the file system or the infotainment to come back.'],
  ['3', 'Nothing delays it or fakes it', 'The call runs above the busy work, and the kernel security policy is written so that other software cannot pose as the crash sensor.'],
]

const WHY = [
  ['Boot image start-up', 'A call service that only starts after the whole system is up is late exactly when it matters.', 'qnx/ecalld/ecalld.c'],
  ['Resource managers', 'The trigger, the status and the incident are files in /dev, each with one owner that answers every message.', 'qnx/common/rm.c'],
  ['Priority scheduling', 'A busy infotainment system must not push the call down the queue.', 'qnx/ivisim/ivisim.c'],
  ['High availability manager', 'A call service that stops answering is ended and restarted, and resumes from the journal.', 'qnx/ecalld/ecalld.c'],
]

export default function Home({ onTour }: { onTour: () => void }) {
  return (
    <>
      <section className="hero wrap" data-tour="hero">
        <div className="hero-copy">
          <Label>112 · NG eCall · QNX 8.0</Label>
          <h1><span>Nobody </span><span>saw it. </span><span>The car </span><span><em>called.</em></span></h1>
          <p className="subline">At 01:40 on a country road, the car is the only bystander. Bystander makes sure it still calls 112 when the crash has just reset its computer.</p>
          <div className="buttons">
            <button className="btn ember" onClick={onTour}>Watch the call</button>
            <Link className="btn" to="/desk">Open the desk</Link>
          </div>
        </div>
        <HeroScene />
      </section>

      <section className="wrap stats" aria-label="Results so far">
        <div className="stat glow"><p className="big"><Ticker value={facts.crash_records} /></p><p>real crash-test recordings replayed, from the NHTSA database</p></div>
        <div className="stat glow"><p className="big"><Ticker value={facts.host.exactly_one} /><small>/{facts.host.runs}</small></p><p>faulted runs that reached the desk as exactly one incident (computer build, simulated desk)</p></div>
        <div className="stat glow"><p className="big"><Ticker value={facts.noncrash.recorded_events_that_called} /></p><p>calls from {facts.noncrash.recorded_events} recorded braking, turning and pothole events</p></div>
      </section>

      <section className="wrap section" data-tour="moment">
        <Label n="01">The moment</Label>
        <h2>The crash takes the computer. The call is already written down.</h2>
        <ol className="moment">
          {MOMENT.map((s) => (
            <li key={s.title}>
              <Reveal className="card glow">
                <svg viewBox="0 0 112 72" aria-hidden="true" fill="none" stroke="var(--rust)" strokeWidth="2.4" strokeLinecap="round" strokeLinejoin="round"><path d={s.art} /></svg>
                <time className="mono">{s.time}</time><h3>{s.title}</h3><p>{s.text}</p>
              </Reveal>
            </li>
          ))}
        </ol>
      </section>

      <section className="wrap section">
        <Label n="02">Three promises</Label>
        <h2>What the car holds on to</h2>
        <div className="promises">
          {PROMISES.map(([n, title, text]) => (
            <Reveal key={n} className="card glow promise"><span className="numeral" aria-hidden="true">{n}</span><h3>{title}</h3><p>{text}</p></Reveal>
          ))}
        </div>
      </section>

      <section className="night-band" data-tour="desk">
        <div className="wrap section">
          <Label n="03">The desk</Label>
          <h2>One crash, one incident, even across a reset</h2>
          <p className="lede">A real side-impact recording. The computer resets before anything is sent.</p>
          <DeskReplay record={sidePole} fault="H1" journal compact />
          <p><Link className="btn ember" to="/desk">Open the full desk</Link></p>
        </div>
      </section>

      <section className="wrap section" data-tour="proof">
        <Label n="04">Proof</Label>
        <h2>Break it on purpose</h2>
        <p className="lede">Every crash recording, under each fault. The last row removes the journal and shows what that costs.</p>
        <ProofTable />
        <p><Link className="btn" to="/evidence">See the evidence</Link></p>
      </section>

      <section className="night-band" data-tour="why">
        <div className="wrap section">
          <Label n="05">Why QNX</Label>
          <h2>Each promise rests on something the system does</h2>
          <ul className="why">
            {WHY.map(([what, stops, file]) => (<li key={what}><h3>{what}</h3><p>{stops}</p><code>{file}</code></li>))}
          </ul>
          <p className="dim">The QNX programs are written; runs on a QNX 8.0 guest have not been recorded yet. The Evidence page lists only what has been run.</p>
        </div>
      </section>

      <section className="wrap section clock">
        <Label n="06">Regulation clock</Label>
        <h2 className="year">1 January 2027</h2>
        <p className="lede">From this date, a new EU car approved since April 2018 whose emergency call is not built for 4G and 5G networks loses its certificate of conformity.</p>
        <p className="sources">Sources: <a href="https://eur-lex.europa.eu/eli/reg_del/2024/1180/oj/eng">Regulation (EU) 2024/1180, Article 2(3)</a> and <a href="https://eur-lex.europa.eu/eli/reg_del/2025/1871/oj">Regulation (EU) 2025/1871, Article 3(3)</a>.</p>
      </section>
    </>
  )
}
