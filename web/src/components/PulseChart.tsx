import { useEffect, useMemo, useRef, useState } from 'react'
import { pulseOf, type CrashRecord } from '../lib/core'

const H = 230
const PAD = { l: 46, r: 46, t: 14, b: 28 }

// Longitudinal and lateral acceleration (g) and the speed change built from them (km/h).
export function PulseChart({ record, triggerMs, resetMs }: { record: CrashRecord; triggerMs: number; resetMs?: number }) {
  const [pulse, setPulse] = useState<Int16Array | null>(null)
  const [width, setWidth] = useState(640)
  const [at, setAt] = useState<number | null>(null)
  const box = useRef<HTMLDivElement>(null)
  useEffect(() => { let live = true; setPulse(null); pulseOf(record.test).then((p) => live && setPulse(p)); return () => { live = false } }, [record.test])
  useEffect(() => {
    const el = box.current!
    const ro = new ResizeObserver(() => setWidth(el.clientWidth))
    ro.observe(el)
    return () => ro.disconnect()
  }, [])

  const series = useMemo(() => {
    if (!pulse) return null
    const rows: { t: number; x: number; y: number; dv: number }[] = []
    let vx = 0, vy = 0
    for (let i = 0; i < pulse.length / 2; i++) {
      const x = pulse[2 * i] / 100, y = pulse[2 * i + 1] / 100
      vx += x * 9.80665 * 1e-4 * 3.6
      vy += y * 9.80665 * 1e-4 * 3.6
      if (i % 10 === 0) rows.push({ t: record.t0 + i / 10, x, y, dv: Math.hypot(vx, vy) })
    }
    return rows
  }, [pulse, record.t0])

  const w = Math.max(280, width)
  let body = null
  if (series) {
    const t0 = series[0].t, t1 = series[series.length - 1].t
    const g = Math.max(10, ...series.map((r) => Math.max(Math.abs(r.x), Math.abs(r.y))))
    const v = Math.max(10, ...series.map((r) => r.dv))
    const X = (t: number) => PAD.l + ((t - t0) / (t1 - t0)) * (w - PAD.l - PAD.r)
    const Yg = (a: number) => PAD.t + (1 - (a + g) / (2 * g)) * (H - PAD.t - PAD.b)
    const Yv = (a: number) => H - PAD.b - (a / v) * (H - PAD.t - PAD.b)
    const line = (f: (r: NonNullable<typeof series>[number]) => number) => series.map((r, i) => `${i ? 'L' : 'M'}${X(r.t).toFixed(1)} ${f(r).toFixed(1)}`).join('')
    const cur = at == null ? null : series.reduce((a, b) => (Math.abs(b.t - at) < Math.abs(a.t - at) ? b : a))
    body = (
      <svg width={w} height={H} role="img" aria-label={`Crash pulse of NHTSA test ${record.test}; trigger at ${triggerMs} milliseconds`}
        onPointerMove={(e) => { const r = e.currentTarget.getBoundingClientRect(); setAt(t0 + ((e.clientX - r.left - PAD.l) / (w - PAD.l - PAD.r)) * (t1 - t0)) }}
        onPointerLeave={() => setAt(null)}>
        {triggerMs >= 0 && <rect x={X(Math.max(t0, triggerMs - 150))} y={PAD.t} width={X(triggerMs) - X(Math.max(t0, triggerMs - 150))} height={H - PAD.t - PAD.b} fill="#F2A33A" opacity=".12" />}
        {[-g, 0, g].map((a) => (<g key={a}><line x1={PAD.l} x2={w - PAD.r} y1={Yg(a)} y2={Yg(a)} stroke="#F4EEE6" strokeOpacity=".12" /><text x={PAD.l - 6} y={Yg(a) + 4} textAnchor="end" className="axis">{a.toFixed(0)} g</text></g>))}
        {[0, v].map((a) => (<text key={a} x={w - PAD.r + 6} y={Yv(a) + 4} className="axis amber">{a.toFixed(0)}</text>))}
        {[0, 100, 200, 300].filter((t) => t <= t1).map((t) => (<text key={t} x={X(t)} y={H - 8} textAnchor="middle" className="axis">{t} ms</text>))}
        <path d={line((r) => Yg(r.y))} fill="none" stroke="#8FB59A" strokeWidth="1.2" />
        <path d={line((r) => Yg(r.x))} fill="none" stroke="#F4EEE6" strokeWidth="1.2" />
        <path d={line((r) => Yv(r.dv))} fill="none" stroke="#F2A33A" strokeWidth="1.6" />
        {triggerMs >= 0 && <line x1={X(triggerMs)} x2={X(triggerMs)} y1={PAD.t} y2={H - PAD.b} stroke="#E0561B" strokeWidth="1.5" />}
        {resetMs != null && resetMs >= 0 && resetMs <= t1 && <line x1={X(resetMs)} x2={X(resetMs)} y1={PAD.t} y2={H - PAD.b} stroke="#FF8A7A" strokeDasharray="4 4" />}
        {cur && (<g><line x1={X(cur.t)} x2={X(cur.t)} y1={PAD.t} y2={H - PAD.b} stroke="#F4EEE6" strokeOpacity=".5" />
          <text x={PAD.l + 6} y={PAD.t + 10} className="axis strong">{cur.t.toFixed(0)} ms · x {cur.x.toFixed(1)} g · y {cur.y.toFixed(1)} g · {cur.dv.toFixed(1)} km/h</text></g>)}
      </svg>
    )
  }
  return (
    <div className="chart">
      <div ref={box} style={{ height: H }}>{body ?? <p className="mono dim">Loading the recording…</p>}</div>
      <p className="legend"><span className="k k-x">Along the car</span><span className="k k-y">Across</span><span className="k k-v">Speed change, km/h</span><span className="k k-t">Trigger</span></p>
    </div>
  )
}
