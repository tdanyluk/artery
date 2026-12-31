// Saves a page with its styles in it and without scripts, for engine/tests/again. usage: save-page.mjs url out.html [seconds]
import { writeFileSync } from 'fs'
import { start, sleep } from './cdp.mjs'
const [, , url, out, secs = '10'] = process.argv; setTimeout(() => process.exit(1), 60000)
const c = await start('engine/out/blood-browser.exe', {}, true), t = await c.open()
await t.send('Page.enable'); await t.send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 688, deviceScaleFactor: 1.5, mobile: false }); await t.send('Page.navigate', { url }); await sleep(+secs * 1000)
const expression = `(() => { let css = ''; for (const s of document.styleSheets) try { if (!s.media.length || matchMedia(s.media.mediaText).matches) for (const r of s.cssRules) css += r.cssText + '\\n' } catch {}
  const d = document.documentElement.cloneNode(true); for (const e of d.querySelectorAll('script,style,link,iframe,noscript')) e.remove()
  const s = document.createElement('style'); s.textContent = css; d.querySelector('head').append(s); return '<!DOCTYPE html>' + d.outerHTML })()`
const r = await t.send('Runtime.evaluate', { expression, returnByValue: true }); writeFileSync(out, r.result.value ?? JSON.stringify(r)); console.log(out, r.result.value?.length)
c.stop(); process.exit(0)
