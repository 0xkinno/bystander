import { StrictMode, Suspense, lazy, useCallback, useEffect, useState } from 'react'
import { createRoot } from 'react-dom/client'
import { BrowserRouter, Link, NavLink, Route, Routes, useLocation, useSearchParams } from 'react-router-dom'
import '@fontsource/big-shoulders-display/latin-800'
import '@fontsource/big-shoulders-display/latin-900'
import '@fontsource/instrument-serif/latin-400-italic'
import '@fontsource/jetbrains-mono/latin-400'
import './styles.css'
import { facts } from './lib/core'
import { Mark } from './components/Ui'
import { Tour } from './components/Tour'
import Home from './pages/Home'
import Evidence from './pages/Evidence'
import Judges from './pages/Judges'

const Desk = lazy(() => import('./pages/Desk'))
const Lab = lazy(() => import('./pages/Lab'))
const Codelab = lazy(() => import('./pages/Codelab'))

const LINKS = [['/', 'The call'], ['/desk', 'Desk'], ['/lab', 'Crash lab'], ['/evidence', 'Evidence'], ['/codelab', 'Codelab'], ['/judges', 'For judges']]

function Nav({ onTour }: { onTour: () => void }) {
  const [open, setOpen] = useState(false)
  const { pathname } = useLocation()
  useEffect(() => setOpen(false), [pathname])
  return (
    <header className="nav">
      <Link to="/" className="brand"><Mark />Bystander</Link>
      <button className="menu" aria-expanded={open} onClick={() => setOpen(!open)}>{open ? 'Close' : 'Menu'}</button>
      <div className={open ? 'navbody open' : 'navbody'}>
        <nav aria-label="Main">{LINKS.map(([to, t]) => <NavLink key={to} to={to} end>{t}</NavLink>)}</nav>
        <span className="status"><i />{facts.qnx ? 'Recorded on QNX 8.0' : 'QNX runs: pending'}</span>
        <button className="btn ember small" onClick={() => { setOpen(false); onTour() }}>Watch the call</button>
      </div>
    </header>
  )
}

function App() {
  const [q, setQ] = useSearchParams()
  const { pathname } = useLocation()
  const tour = q.get('tour') === '1'
  const start = useCallback(() => setQ((p) => { p.set('tour', '1'); return p }), [setQ])
  const stop = useCallback(() => setQ((p) => { p.delete('tour'); p.delete('render'); return p }, { replace: true }), [setQ])
  useEffect(() => { if (!tour) window.scrollTo(0, 0) }, [pathname]) // eslint-disable-line
  useEffect(() => {
    if (matchMedia('(hover: none), (prefers-reduced-motion: reduce)').matches) return
    const move = (e: PointerEvent) => {
      const card = (e.target as Element).closest<HTMLElement>('.glow')
      if (!card) return
      const r = card.getBoundingClientRect()
      card.style.setProperty('--x', `${e.clientX - r.left}px`)
      card.style.setProperty('--y', `${e.clientY - r.top}px`)
    }
    addEventListener('pointermove', move, { passive: true })
    return () => removeEventListener('pointermove', move)
  }, [])

  return (
    <>
      <a className="skip" href="#main">Skip to content</a>
      <Nav onTour={start} />
      <main id="main">
        <Suspense fallback={<p className="wrap section first mono">Loading…</p>}>
          <Routes>
            <Route path="/" element={<Home onTour={start} />} />
            <Route path="/desk" element={<Desk />} />
            <Route path="/lab" element={<Lab />} />
            <Route path="/evidence" element={<Evidence />} />
            <Route path="/codelab" element={<Codelab />} />
            <Route path="/judges" element={<Judges onTour={start} />} />
            <Route path="*" element={<Home onTour={start} />} />
          </Routes>
        </Suspense>
      </main>
      <footer className="foot">
        <div className="wrap">
          <p className="brand"><Mark />Bystander</p>
          <p><a href="https://github.com/0xkinno/bystander">Repository</a> · <a href="https://youtu.be/TZe-fPY598Q">Demo video</a> · Apache-2.0 · Built for the QNX 8.0 hackathon, Automotive and Mobility.</p>
          <p className="dim">Replays on this site run the core code in your browser. Crash recordings are NHTSA data; position, network and desk are stand-ins. See <Link to="/evidence">Evidence</Link>.</p>
        </div>
      </footer>
      {tour && <Tour onClose={stop} auto={q.get('render') === '1'} />}
    </>
  )
}

createRoot(document.getElementById('root')!).render(
  <StrictMode><BrowserRouter><App /></BrowserRouter></StrictMode>,
)
