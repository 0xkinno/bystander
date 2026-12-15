// Copies the committed data the site shows into web/, so the site can be built on its own.
// --check fails if a copy is out of date.
import { readFileSync, writeFileSync, existsSync, mkdirSync, readdirSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import path from 'node:path'

const web = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const root = path.resolve(web, '..')
const check = process.argv.includes('--check')
const manifest = JSON.parse(readFileSync(path.join(root, 'data/nhtsa/manifest.json'), 'utf8'))
const records = manifest.tests.map((t) => ({
  test: t.test_no, family: t.family, file: t.file, make: t.make, model: t.model, year: t.model_year,
  title: t.test_type, speed: t.closing_speed_kmh, t0: t.t0_ms,
  url: t.channels.X.url, plausible: t.plausible !== false,
}))
const track = readFileSync(path.join(root, 'data/gnss/track.csv'), 'utf8')
// Recorded guest runs for the desk: one run per image and fault row, newest campaign first.
// Console and desk lines are copied as recorded; lines that are only boot noise are dropped.
const KEEP = /(ecalld: |bxhold: |ivisim: |slm: |infotainment: |mount: Can't mount|No system file system|---> Starting slogger2|---> Mounting file systems|---> Starting Networking|Startup complete|QNX \S+ 8\.)/
const SHOWN = ['F3', 'F0', 'F4', 'F5', 'F6', 'F7', 'F15', 'F16', 'F6k', 'F4k', 'F11', 'F2', 'F1', 'F8', 'F9', 'F10', 'F13', 'F14', 'I1']
function guestRuns() {
  const runs = []
  const taken = new Set()
  for (const set of ['counted-2', 'counted-1']) {
    const dir = path.join(root, 'evidence', set)
    if (!existsSync(dir)) continue
    const metas = readdirSync(dir).filter((n) => existsSync(path.join(dir, n, 'meta.json'))).sort()
      .map((name) => ({ name, meta: JSON.parse(readFileSync(path.join(dir, name, 'meta.json'), 'utf8')) }))
    // Record 10662 first where it was run: the same crash on every row is easiest to compare.
    metas.sort((a, b) => Number(b.meta.record === '10662.bin') - Number(a.meta.record === '10662.bin'))
    for (const { name, meta } of metas) {
      const key = `${meta.image}/${meta.row}`
      if (taken.has(key) || meta.verdict === 'VOID') continue
      taken.add(key)
      const read = (f) => (existsSync(path.join(dir, name, f)) ? readFileSync(path.join(dir, name, f), 'utf8') : '')
      const lines = []
      let boots = 0
      for (const raw of read('console.log').split(/\r?\n/)) {
        const m = KEEP.exec(raw)
        if (!m || raw.includes("echo bx''")) continue
        const line = raw.slice(m.index).trim()
        if (line.startsWith('---> Starting slogger2') && boots++ > 0) lines.push(null) // the machine came back
        lines.push(line)
      }
      runs.push({
        set, name, image: meta.image, row: meta.row, verdict: meta.verdict, record: Number(meta.record.replace('.bin', '')),
        lines,
        desk: read('desk.jsonl').split('\n').filter(Boolean).map((l) => JSON.parse(l))
          .filter((e) => ['invite', 'msd_update', 'unanswered'].includes(e.event))
          .map(({ event, incident, attempt, cseq, msd }) => ({ event, incident, attempt, cseq, msd })),
        status: read('guest_status.txt').trim(),
        incidentText: read('guest_incident.txt').trim(),
      })
    }
  }
  return runs.sort((a, b) => b.set.localeCompare(a.set) || SHOWN.indexOf(a.row) - SHOWN.indexOf(b.row) || a.image.localeCompare(b.image))
}

// The codelab is written once, as Markdown; the site page is built from it. Only the forms it uses are handled.
const escape = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')
const inline = (s) => escape(s)
  .replace(/`([^`]+)`/g, '<code>$1</code>')
  .replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>')
  .replace(/\[([^\]]+)\]\((https:[^)]+)\)/g, '<a href="$2">$1</a>')
function codelab() {
  const text = readFileSync(path.join(root, 'codelab/finish-the-job-after-a-reset/README.md'), 'utf8').replace(/\r/g, '')
  const steps = text.split(/^## /m).slice(1).map((block) => {
    const lines = block.split('\n')
    const title = lines.shift()
    const minutes = /^Duration: (\d+):/.test(lines[0]) ? Number(/(\d+):/.exec(lines.shift())[1]) : null
    const html = []
    let list = []
    let para = []
    let aside = false
    const flush = () => {
      if (para.length) html.push(`<p>${inline(para.join(' '))}</p>`)
      if (list.length) html.push(`<ul class="plain">${list.map((x) => `<li>${inline(x)}</li>`).join('')}</ul>`)
      para = []
      list = []
    }
    for (let i = 0; i < lines.length; i++) {
      const line = lines[i]
      if (line.startsWith('```')) {
        flush()
        const code = []
        while (++i < lines.length && !lines[i].startsWith('```')) code.push(lines[i])
        html.push(`<pre class="console" tabindex="0">${escape(code.join('\n'))}</pre>`)
      } else if (line.startsWith('### ')) {
        flush()
        html.push(`<h3 class="h3">${inline(line.slice(4))}</h3>`)
      } else if (line.startsWith('<aside') || line.startsWith('</aside')) {
        flush()
        aside = line.startsWith('<aside')
        html.push(line) // the only raw HTML the codelab uses, written in the repository
      } else if (aside) {
        html.push(line)
      } else if (line.startsWith('|')) {
        flush()
        const rows = [line]
        while (lines[i + 1]?.startsWith('|')) rows.push(lines[++i])
        const cells = (row) => row.split('|').slice(1, -1).map((c) => c.trim())
        html.push(`<div class="tablewrap" tabindex="0"><table><thead><tr>${cells(rows[0]).map((c) => `<th>${inline(c)}</th>`).join('')}</tr></thead><tbody>${rows.slice(2).map((r) => `<tr>${cells(r).map((c) => `<td>${inline(c)}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`)
      } else if (line.startsWith('* ')) {
        if (para.length) flush()
        list.push(line.slice(2))
      } else if (list.length && line.startsWith('  ')) {
        list[list.length - 1] += ' ' + line.trim()
      } else if (!line.trim()) {
        flush()
      } else {
        para.push(line.trim())
      }
    }
    flush()
    return { title, minutes, html: html.join('') }
  })
  return { title: /^title: (.*)$/m.exec(text)[1], summary: /^summary: (.*)$/m.exec(text)[1], steps }
}

const out = [
  ['src/data/codelab.json', Buffer.from(JSON.stringify(codelab()) + '\n')],
  ['src/data/guest-runs.json', Buffer.from(JSON.stringify(guestRuns()) + '\n')],
  ['src/data/facts.json', readFileSync(path.join(root, 'docs/FACTS.json'))],
  ['src/data/records.json', Buffer.from(JSON.stringify(records) + '\n')],
  ['src/data/track.csv', Buffer.from(track)],
  ...manifest.tests.map((t) => [`public/pulses/${path.basename(t.file)}`, readFileSync(path.join(root, 'data/nhtsa', t.file))]),
]
let stale = 0
for (const [rel, bytes] of out) {
  const to = path.join(web, rel)
  if (check) {
    if (!existsSync(to) || !readFileSync(to).equals(bytes)) { console.error('stale: ' + rel); stale++ }
  } else {
    mkdirSync(path.dirname(to), { recursive: true })
    writeFileSync(to, bytes)
  }
}
console.log(check ? (stale ? `${stale} stale copies` : 'web copies match') : `synced ${out.length} files`)
process.exit(stale ? 1 : 0)
