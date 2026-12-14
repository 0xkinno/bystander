// Copies the committed data the site shows into web/, so the site can be built on its own.
// --check fails if a copy is out of date.
import { readFileSync, writeFileSync, existsSync, mkdirSync } from 'node:fs'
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
const out = [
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
