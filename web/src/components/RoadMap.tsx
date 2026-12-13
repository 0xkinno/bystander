import { useEffect, useRef, useState } from 'react'
import L from 'leaflet'
import 'leaflet/dist/leaflet.css'
import { track } from '../lib/core'

const CRASH = track[track.length - 10] // where the recorded position is taken in every replay

// Full view: OpenStreetMap. Small view, or if tiles fail: a drawn sketch, and it says so.
export function RoadMap({ open, compact }: { open: boolean; compact: boolean }) {
  const el = useRef<HTMLDivElement>(null)
  const marker = useRef<L.CircleMarker>()
  const [failed, setFailed] = useState(false)
  useEffect(() => {
    if (compact || failed || !el.current) return
    const map = L.map(el.current, { scrollWheelZoom: false }).setView(CRASH, 15)
    let loaded = 0
    L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', { maxZoom: 18, attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors' })
      .on('tileload', () => loaded++)
      .on('tileerror', () => { if (!loaded) setFailed(true) })
      .addTo(map)
    L.polyline(track, { color: '#8C3A14', weight: 3, dashArray: '6 6' }).addTo(map)
    marker.current = L.circleMarker(CRASH, { radius: 9, color: '#15110E', weight: 3, fillColor: '#E0561B', opacity: 0, fillOpacity: 0 }).addTo(map)
    const ro = new ResizeObserver(() => map.invalidateSize())
    ro.observe(el.current)
    return () => { ro.disconnect(); map.remove() }
  }, [compact, failed])
  useEffect(() => { marker.current?.setStyle({ fillOpacity: open ? 1 : 0, opacity: open ? 1 : 0 }) })

  if (!compact && !failed) return <div ref={el} className="leaf" role="region" aria-label="Map of the incident position" />
  return (
    <div className="leaf sketch">
      <svg viewBox="0 0 400 300" preserveAspectRatio="xMidYMid slice" role="img" aria-label="Sketch of the road with the incident position">
        {[40, 90, 140, 190, 240].map((y) => <path key={y} d={`M-10 ${y}C90 ${y - 30} 180 ${y + 40} 410 ${y - 6}`} fill="none" stroke="#F4EEE6" strokeOpacity=".08" />)}
        <path d="M-10 190C110 180 210 150 410 96" fill="none" stroke="#F4EEE6" strokeOpacity=".55" strokeWidth="9" />
        <path d="M-10 190C110 180 210 150 410 96" fill="none" stroke="#15110E" strokeWidth="1.5" strokeDasharray="8 8" />
        {open && (<g><circle cx="226" cy="146" r="26" fill="#E0561B" opacity=".2" /><circle cx="226" cy="146" r="9" fill="#E0561B" stroke="#F4EEE6" strokeWidth="2" /></g>)}
        <text x="200" y="262" textAnchor="middle" className="svgmono" fill="#F4EEE6" opacity=".7">53.9082 N 9.4290 W</text>
      </svg>
      {failed && <p className="maperr mono">Map tiles failed to load; this is a sketch.</p>}
    </div>
  )
}
