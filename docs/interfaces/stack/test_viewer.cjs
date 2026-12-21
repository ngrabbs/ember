// Run with Node.js and Playwright. CHROME can select a local Chromium executable.
const assert = require('node:assert/strict')
const { test } = require('node:test')
const { join } = require('node:path')
const { pathToFileURL } = require('node:url')
const { chromium } = require('playwright')

test('the contact map opens at H1/H2 after panning the other views', async t => {
  const browser = await chromium.launch({ executablePath: process.env.CHROME })
  t.after(() => browser.close())
  const page = await browser.newPage({ viewport: { width: 390, height: 844 }, offline: true })
  await page.goto(pathToFileURL(join(__dirname, 'EMBER-stack.html')).href)
  for (const id of ['design', 'early', 'isolated', 'contact']) {
    await page.locator(`label[for="v${id}"]`).click()
    const panel = page.locator('section:visible')
    assert.equal(await panel.getAttribute('id'), id)
    const svg = panel.locator('svg')
    const left = (await panel.boundingBox()).x
    assert.equal((await svg.boundingBox()).x, left)
    if (id === 'contact') {
      for (const header of ['H1', 'H2']) {
        const box = await panel.getByText(header, { exact: true }).boundingBox()
        assert.ok(box.x >= left && box.x + box.width <= 390)
      }
    }
    await panel.evaluate(el => { el.scrollLeft = el.scrollWidth })
    assert.ok((await svg.boundingBox()).x < left, 'the diagram can pan independently')
  }
  await page.locator('#vcontact').focus()
  await page.keyboard.press('ArrowLeft')
  assert.equal(await page.locator('section:visible').getAttribute('id'), 'isolated')
})
