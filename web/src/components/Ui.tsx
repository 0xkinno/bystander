import { motion, useInView, useReducedMotion } from 'framer-motion'
import { useEffect, useRef, useState, type ReactNode } from 'react'

export function Mark({ size = 26 }: { size?: number }) {
  return (
    <svg width={size} height={size} viewBox="0 0 32 32" aria-hidden="true">
      <circle cx="9" cy="23" r="6" fill="var(--ember)" />
      <path d="M9 5a18 18 0 0 1 18 18" fill="none" stroke="currentColor" strokeWidth="3.4" strokeLinecap="round" />
    </svg>
  )
}

export function Reveal({ children, className }: { children: ReactNode; className?: string }) {
  const still = useReducedMotion()
  return (
    <motion.div className={className} initial={still ? false : { opacity: 0, y: 12 }}
      whileInView={{ opacity: 1, y: 0 }} viewport={{ once: true, margin: '-40px' }} transition={{ duration: 0.5 }}>
      {children}
    </motion.div>
  )
}

export function Label({ n, children }: { n?: string; children: ReactNode }) {
  return <p className="label">{n && <b>{n}</b>}{children}</p>
}

export function Ticker({ value, decimals = 0 }: { value: number; decimals?: number }) {
  const ref = useRef<HTMLSpanElement>(null)
  const seen = useInView(ref, { once: true })
  const still = useReducedMotion()
  const [n, setN] = useState(0)
  useEffect(() => {
    if (!seen) return
    if (still) { setN(value); return }
    let id = 0
    const start = performance.now()
    const step = (now: number) => {
      const k = Math.min(1, (now - start) / 900)
      setN(value * (1 - (1 - k) ** 3))
      if (k < 1) id = requestAnimationFrame(step)
    }
    id = requestAnimationFrame(step)
    return () => cancelAnimationFrame(id)
  }, [seen, value, still])
  return <span ref={ref}>{n.toFixed(decimals)}</span>
}
