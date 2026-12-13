import { useState } from 'react'
import { eventText, stamp, type LabEvent } from '../lib/core'

export function Timeline({ events, upTo = Infinity }: { events: LabEvent[]; upTo?: number }) {
  const [raw, setRaw] = useState(false)
  return (
    <div>
      <ol className="timeline">
        {events.filter((e) => e.t <= upTo).map((e, i) => (
          <li key={i} className={`ev ev-${e.what}`}>
            <time>{stamp(e.t)}</time>
            <span className="who">{e.who === 'car' ? 'Car' : 'Desk'}</span>
            <span className="what">
              {eventText[e.what] ?? e.what}
              {e.what === 'invite_sent' && `, ${e.detail}`}
              {raw && <code>{e.t} ms {e.who} {e.what} {e.detail}</code>}
            </span>
          </li>
        ))}
      </ol>
      <button className="linkbtn" onClick={() => setRaw(!raw)} aria-pressed={raw}>{raw ? 'Hide raw lines' : 'Show raw lines'}</button>
    </div>
  )
}
