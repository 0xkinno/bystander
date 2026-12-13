// Night road, hand drawn: the car is off the road; its call leaves for the desk.
export function HeroScene() {
  return (
    <figure className="scene">
      <svg viewBox="0 0 640 560" role="img" aria-label="A car off the edge of a country road at night. A dashed amber arc carries its call to an emergency desk.">
        <defs>
          <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">
            <stop offset="0" stopColor="#15110E" /><stop offset="1" stopColor="#2A1E16" />
          </linearGradient>
          <linearGradient id="beam" x1="0" y1="0" x2="1" y2="0">
            <stop offset="0" stopColor="#F2A33A" stopOpacity=".55" /><stop offset="1" stopColor="#F2A33A" stopOpacity="0" />
          </linearGradient>
          <radialGradient id="halo"><stop offset="0" stopColor="#F2A33A" stopOpacity=".35" /><stop offset="1" stopColor="#F2A33A" stopOpacity="0" /></radialGradient>
          <filter id="grain"><feTurbulence type="fractalNoise" baseFrequency=".85" numOctaves="2" stitchTiles="stitch" /><feColorMatrix values="0 0 0 0 1  0 0 0 0 .93  0 0 0 0 .82  0 0 0 .09 0" /></filter>
        </defs>
        <rect width="640" height="560" fill="url(#sky)" />
        {[[70, 210], [132, 168], [238, 96], [300, 150], [356, 70], [430, 118], [505, 58], [566, 160], [602, 92], [268, 34], [40, 62]].map(([x, y], i) => (
          <circle key={i} cx={x} cy={y} r={i % 3 ? 1 : 1.6} fill="#F4EEE6" opacity=".55" />
        ))}
        {/* hills */}
        <path d="M0 250C80 222 150 214 232 232c60 13 110 2 164-19 66-25 148-21 244 17v330H0z" fill="#1F1812" />
        {/* road to a vanishing point at 62% width */}
        <path d="M397 228 30 560h452z" fill="#120E0B" />
        <path d="M397 228 30 560M397 228l85 332" stroke="#F4EEE6" strokeOpacity=".32" strokeWidth="1.5" fill="none" />
        <path d="M397 236 256 560" stroke="#F4EEE6" strokeOpacity=".5" strokeWidth="3" strokeDasharray="4 7 8 14 14 22 22 34 34 50 48 70" fill="none" />
        {/* roadside posts */}
        {[[425, 262, 14], [447, 318, 26], [478, 396, 44]].map(([x, y, h], i) => (
          <g key={i}><rect x={x} y={y - h} width={3 + i} height={h} fill="#3A2C20" /><circle cx={x + 1.5 + i / 2} cy={y - h + 4} r={2 + i} fill="#F2A33A" /></g>
        ))}
        {/* car in the verge, tilted 8 degrees */}
        <g transform="translate(548 452) rotate(8)">
          <path d="M-78 6 -238 -26v74L-78 22z" fill="url(#beam)" />
          <ellipse cx="6" cy="40" rx="98" ry="10" fill="#000" opacity=".45" />
          <path d="M-80 28V8c0-8 6-13 14-14l26-4 22-25c4-5 10-8 17-8h36c8 0 15 4 20 10l19 25 8 3c6 2 8 6 8 12v21z" fill="#8C3A14" />
          <path d="M-34-10-16-31c2-2 5-4 9-4h15v25zM16-35h16c5 0 9 2 12 6l15 19H16z" fill="#15110E" />
          <path d="M-80 12h13v7h-13z" fill="#F4EEE6" /><path d="M74 8h8v9h-8z" fill="#E0561B" />
          {[-48, 50].map((x) => (<g key={x}><circle cx={x} cy="29" r="15" fill="#0B0807" /><circle cx={x} cy="29" r="6" fill="#6A584A" /></g>))}
          <circle cx="6" cy="-46" r="3.5" fill="#F2A33A" />
        </g>
        {/* the call */}
        <mask id="arcmask">
          <path className="draw" pathLength={1} d="M549 406C520 190 300 66 146 112" stroke="#fff" strokeWidth="12" fill="none" />
        </mask>
        <path d="M549 406C520 190 300 66 146 112" stroke="#F2A33A" strokeWidth="2.6" strokeDasharray="9 8" fill="none" strokeLinecap="round" mask="url(#arcmask)" />
        {/* the desk */}
        <circle cx="108" cy="116" r="62" fill="url(#halo)" />
        <circle className="ring" cx="108" cy="116" r="30" fill="none" stroke="#F2A33A" strokeWidth="1.5" />
        <g stroke="#E0561B" strokeWidth="3" fill="none" strokeLinecap="round" strokeLinejoin="round">
          <path d="M86 112v-6a22 22 0 0 1 44 0v6" />
          <rect x="80" y="108" width="11" height="18" rx="5" /><rect x="125" y="108" width="11" height="18" rx="5" />
          <path d="M130 126c0 9-7 12-17 12" /><path d="M66 154h84M76 154v14M140 154v14" />
        </g>
        <text x="108" y="190" textAnchor="middle" className="svgmono" fill="#F4EEE6" opacity=".8">112 DESK</text>
        <text x="616" y="534" textAnchor="end" className="svgmono" fill="#F4EEE6" opacity=".75">53.9082 N  9.4290 W  01:40:07</text>
        <rect width="640" height="560" filter="url(#grain)" />
        <g stroke="#F2A33A" strokeWidth="1.5" opacity=".8" fill="none"><path d="M18 38V18h20M602 18h20v20M18 522v20h20M622 522v20h-20" /></g>
      </svg>
    </figure>
  )
}
