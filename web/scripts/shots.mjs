// README images, captured from the built site (or a deployed one given as an argument).
import { chromium } from 'playwright'
import { preview } from 'vite'
import { mkdirSync } from 'node:fs'

const external = process.argv[2]
const server = external ? null : await preview({ preview: { port: 4174, strictPort: true } })
const base = (external ?? 'http://localhost:4174').replace(/\/$/, '')
mkdirSync('../docs/img', { recursive: true })
const browser = await chromium.launch()
const page = await browser.newPage({ viewport: { width: 1280, height: 800 }, reducedMotion: 'reduce' })
const shot = async (path, file, ready, scrollTo) => {
  await page.goto(base + path, { waitUntil: 'networkidle' })
  await page.waitForSelector(ready)
  if (scrollTo) await page.locator(scrollTo).first().evaluate((e) => window.scrollTo(0, e.getBoundingClientRect().top + scrollY - 80))
  await page.waitForTimeout(1200)
  await page.screenshot({ path: `../docs/img/${file}` })
}
await shot('/', 'banner.png', '.scene')
await shot('/', 'moment.png', '.moment', '[data-tour="moment"]')
await shot('/desk', 'desk.png', '.desk-card dl', '.pickers')
await shot('/lab', 'lab.png', '.verdict', '.lab')
await shot('/evidence', 'evidence.png', 'table', 'h2:has-text("Kernel refusal")')
await browser.close()
server?.httpServer.close()
