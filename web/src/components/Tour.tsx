import { useEffect, useRef, useState } from 'react'
import { useLocation, useNavigate } from 'react-router-dom'

const STEPS = [
  { path: '/', target: '[data-tour="hero"]', title: 'The moment', text: 'A country road at night. Nobody saw the crash. The car has to make the call itself.' },
  { path: '/', target: '[data-tour="moment"]', title: 'Written down first', text: 'The call is committed to disk before anything is sent, so a reset cannot erase it.' },
  { path: '/', target: '[data-tour="desk"]', title: 'At the desk', text: 'A real crash-test recording, a reset before sending, and still one incident, with the position and the vehicle. What could not be measured is said so.' },
  { path: '/', target: '[data-tour="proof"]', title: 'Broken on purpose', text: 'Each recording under each fault. Remove the journal and the calls are lost.' },
  { path: '/', target: '[data-tour="why"]', title: 'Why QNX', text: 'Boot image start, message passing, priorities and the high availability manager each hold one promise.' },
  { path: '/lab', target: 'main h1', title: 'Try it yourself', text: 'In the crash lab you choose the moment of the reset. The same C code answers.' },
  { path: '/evidence', target: 'main h1', title: 'What is proven so far', text: 'The evidence page separates what has been run from what has not.' },
]

export function Tour({ onClose, auto }: { onClose: () => void; auto: boolean }) {
  const [i, setI] = useState(0)
  const [box, setBox] = useState<{ top: number; left: number; width: number; height: number } | null>(null)
  const nav = useNavigate()
  const loc = useLocation()
  const next = useRef<HTMLButtonElement>(null)
  const step = STEPS[i]
  const there = loc.pathname === step.path

  useEffect(() => { if (!there) nav(step.path + loc.search) }, [i]) // eslint-disable-line
  useEffect(() => {
    if (!there) return
    let raf = 0, scrolled = false
    const follow = () => {
      const el = document.querySelector(step.target)
      if (el) {
        if (!scrolled) { window.scrollTo({ top: el.getBoundingClientRect().top + scrollY - 92, behavior: 'smooth' }); scrolled = true }
        const r = el.getBoundingClientRect()
        setBox((b) => (b && b.top === r.top && b.height === r.height && b.width === r.width ? b : { top: r.top, left: r.left, width: r.width, height: r.height }))
      }
      raf = requestAnimationFrame(follow)
    }
    follow()
    next.current?.focus({ preventScroll: true })
    return () => cancelAnimationFrame(raf)
  }, [there, step])
  useEffect(() => {
    if (!auto) return
    const id = setTimeout(() => (i < STEPS.length - 1 ? setI(i + 1) : onClose()), 7000)
    return () => clearTimeout(id)
  }, [i, auto, onClose])
  useEffect(() => {
    const key = (e: KeyboardEvent) => e.key === 'Escape' && onClose()
    addEventListener('keydown', key)
    return () => removeEventListener('keydown', key)
  }, [onClose])

  return (
    <>
      {box && <div className="spot" style={{ top: box.top, left: box.left, width: box.width, height: box.height }} />}
      <div className="caption" role="dialog" aria-label="Guided tour">
        <p className="mono">{i + 1} of {STEPS.length}</p>
        <h2 className="h3">{step.title}</h2>
        <p>{step.text}</p>
        <div className="chapters">{STEPS.map((s, k) => <button key={k} aria-label={`Step ${k + 1}: ${s.title}`} aria-current={k === i} onClick={() => setI(k)} />)}</div>
        <div className="row between">
          <button className="linkbtn" onClick={onClose}>Close tour</button>
          <span className="row">
            {i > 0 && <button className="btn small ghost-night" onClick={() => setI(i - 1)}>Back</button>}
            <button ref={next} className="btn small ember" onClick={() => (i < STEPS.length - 1 ? setI(i + 1) : onClose())}>{i < STEPS.length - 1 ? 'Next' : 'Finish'}</button>
          </span>
        </div>
      </div>
    </>
  )
}
