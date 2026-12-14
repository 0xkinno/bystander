// Loads every page at six sizes in Chromium: console errors, axe (WCAG 2.2 AA),
// horizontal scroll, overlapping text, and a full-page screenshot to look at.
//   npm run build && npm run audit:ui          audits the built site
//   node scripts/audit.mjs https://example     audits a deployed site
import { chromium } from 'playwright'
import AxeBuilder from '@axe-core/playwright'
import { preview } from 'vite'
import { mkdirSync, writeFileSync } from 'node:fs'

const sizes = [[390, 844], [412, 915], [768, 1024], [1280, 800], [1440, 900], [1920, 1080]]
const pages = [['home', '/'], ['desk', '/desk'], ['lab', '/lab'], ['evidence', '/evidence'], ['judges', '/judges'], ['codelab', '/codelab']]
const external = process.argv[2]
const server = external ? null : await preview({ preview: { port: 4173, strictPort: true } })
const base = (external ?? 'http://localhost:4173').replace(/\/$/, '')
mkdirSync('test-results', { recursive: true })

const browser = await chromium.launch()
const report = []
let failures = 0
for (const [width, height] of sizes) {
  const context = await browser.newContext({ viewport: { width, height }, hasTouch: width < 768, reducedMotion: 'reduce' })
  for (const [name, path] of pages) {
    const page = await context.newPage()
    const errors = []
    page.on('console', (m) => m.type() === 'error' && errors.push(m.text()))
    page.on('pageerror', (e) => errors.push(e.message))
    await page.goto(base + path, { waitUntil: 'networkidle' })
    if (name === 'home' || name === 'desk') await page.waitForSelector('.desk-card')
    if (name === 'lab') await page.waitForSelector('.verdict')
    // Scroll through once so reveal-on-view content is on screen for the capture.
    for (let y = 0; y < await page.evaluate(() => document.body.scrollHeight); y += height * 0.8) {
      await page.mouse.wheel(0, height * 0.8)
      await page.waitForTimeout(60)
    }
    await page.evaluate(() => window.scrollTo(0, 0))
    await page.waitForTimeout(700)
    const sideScroll = await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth)
    const overlaps = await page.evaluate(() => {
      const els = [...document.querySelectorAll('main h1, main h2, main h3, main p, main .btn, main select, main .scene, main dt, main dd')]
        .filter((e) => { const r = e.getBoundingClientRect(); return r.width > 1 && r.height > 1 && !e.closest('.sr-only') })
      const hits = []
      for (let i = 0; i < els.length; i++) for (let j = i + 1; j < els.length; j++) {
        const a = els[i], b = els[j]
        if (a.contains(b) || b.contains(a)) continue
        const x = a.getBoundingClientRect(), y = b.getBoundingClientRect()
        const w = Math.min(x.right, y.right) - Math.max(x.left, y.left)
        const h = Math.min(x.bottom, y.bottom) - Math.max(x.top, y.top)
        if (w > 3 && h > 3) hits.push(`${a.tagName}.${a.className} "${a.textContent.slice(0, 30)}" x ${b.tagName}.${b.className} "${b.textContent.slice(0, 30)}"`)
      }
      return hits
    })
    const axe = await new AxeBuilder({ page }).withTags(['wcag2a', 'wcag2aa', 'wcag21aa', 'wcag22aa']).analyze()
    const violations = axe.violations.map((v) => `${v.id}: ${v.nodes.slice(0, 3).map((n) => n.target.join(' ')).join(' | ')}`)
    await page.screenshot({ path: `test-results/${name}-${width}.png`, fullPage: true })
    const bad = errors.length + violations.length + overlaps.length + (sideScroll > 0 ? 1 : 0)
    failures += bad
    report.push({ page: name, width, errors, violations, overlaps: overlaps.slice(0, 6), sideScroll })
    console.log(`${name.padEnd(9)} ${String(width).padStart(4)}  errors ${errors.length}  axe ${violations.length}  overlaps ${overlaps.length}  sideScroll ${sideScroll}`)
    for (const line of [...errors.slice(0, 3), ...violations, ...overlaps.slice(0, 4)]) console.log('     ' + line.slice(0, 260))
    await page.close()
  }
  await context.close()
}

// The guided tour and the desk's request for new data, end to end.
const page = await browser.newPage({ viewport: { width: 1440, height: 900 } })
await page.goto(base + '/?tour=1', { waitUntil: 'networkidle' })
for (let i = 1; i < 7; i++) {
  await page.waitForTimeout(900)
  if (i === 3) await page.screenshot({ path: 'test-results/tour-step3.png' })
  await page.getByRole('button', { name: 'Next' }).click()
}
await page.getByRole('button', { name: 'Finish' }).click()
const tourOk = await page.locator('.caption').waitFor({ state: 'detached', timeout: 5000 }).then(() => true, () => false)
await page.goto(base + '/desk', { waitUntil: 'networkidle' })
// The default desk replays a recorded guest run and ends delivered, with a printable sheet.
await page.locator('.desk-card .chip', { hasText: 'Delivered' }).waitFor({ timeout: 30000 })
await page.selectOption('.actions select', 'ambulance')
await page.screenshot({ path: 'test-results/desk-guest.png', fullPage: true })
await page.emulateMedia({ media: 'print' })
await page.evaluate(() => document.body.classList.add('printing-sheet'))
await page.screenshot({ path: 'test-results/sheet-print.png' })
const sheetOk = await page.locator('.sheet').isVisible()
await page.emulateMedia({ media: 'screen' })
if (!sheetOk) failures++
await page.goto(base + '/desk?source=sim', { waitUntil: 'networkidle' })
await page.getByRole('button', { name: 'Request new data' }).click({ timeout: 20000 })
await page.getByText('Desk receives fresh data').waitFor({ timeout: 10000 })
await page.selectOption('.actions select', 'ambulance')
await page.screenshot({ path: 'test-results/desk-after-request.png' })
await page.selectOption('.pickers label:nth-child(4) select', 'nojournal')
await page.getByText('No incident reached the desk').waitFor({ timeout: 15000 })
console.log(`flows: guest replay delivered, printable sheet ${sheetOk ? 'ok' : 'FAILED'}, tour ${tourOk ? 'ok' : 'FAILED'}, request new data ok, journal removed shows lost call ok`)
if (!tourOk) failures++

writeFileSync('test-results/audit.json', JSON.stringify(report, null, 1))
await browser.close()
server?.httpServer.close()
console.log(failures ? `${failures} problems` : 'clean')
process.exit(failures ? 1 : 0)
