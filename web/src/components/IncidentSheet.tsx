import { useState } from 'react'

export const LEVELS = ['assess', 'ambulance', 'ambulance and fire', 'all services']

export type Decision = { level: string; at: string }

export type SheetData = {
  incident: string
  kind: string
  position: string
  heading: string
  vehicle: string
  occupants: string
  impact: string
  speedChange: string
  injury: string
  attempts: string
  source: string
}

// The call-taker's choice, the time they made it, and a clean sheet to hand over.
export function Handover({ data }: { data: SheetData }) {
  const [decision, setDecision] = useState<Decision>()
  const rows: [string, string][] = [
    ['Incident', data.incident],
    ['Type', data.kind],
    ['Position', data.position],
    ['Heading', data.heading],
    ['Vehicle', data.vehicle],
    ['Occupants', data.occupants],
    ['Impact side', data.impact],
    ['Speed change', data.speedChange],
    ['Serious injury (informs triage only)', data.injury],
    ['Attempts', data.attempts],
    ['Dispatch level, chosen by the call-taker', decision ? decision.level : 'not decided'],
    ['Decided at', decision ? decision.at : 'not decided'],
    ['Source', data.source],
  ]
  const print = () => {
    document.body.classList.add('printing-sheet')
    addEventListener('afterprint', () => document.body.classList.remove('printing-sheet'), { once: true })
    window.print()
  }
  return (
    <div className="actions">
      <label>Dispatch level (your decision)
        <select value={decision?.level ?? ''} onChange={(e) => setDecision(e.target.value ? { level: e.target.value, at: new Date().toLocaleString() } : undefined)}>
          <option value="">Not decided</option>
          {LEVELS.map((l) => <option key={l}>{l}</option>)}
        </select>
      </label>
      {decision && <p className="mono ok">Recorded: {decision.level}. The car never chooses this.</p>}
      <button type="button" className="btn ghost-night" onClick={print}>Print incident</button>
      <table className="sheet">
        <caption>Bystander incident sheet. Replay for demonstration, not a live emergency.</caption>
        <tbody>{rows.map(([k, v]) => <tr key={k}><th scope="row">{k}</th><td>{v}</td></tr>)}</tbody>
      </table>
    </div>
  )
}
