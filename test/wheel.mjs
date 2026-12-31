// The wheel over boxes with a scrollbar of their own: where a turn goes on to the page, and where it must not.
import { start, sleep } from './cdp.mjs'
const c = await start(process.argv[2] ?? 'engine/out/blood-browser.exe', {}, true), t = await c.open(); let fails = 0
setTimeout(() => { console.log('FAIL timed out'); c.stop(); process.exit(1) }, 30000)
const box = (id, style) => `<div id=${id} style="height:100px;overflow:auto;${style}"><div style="height:300px">${id}</div></div>`
await t.send('Page.enable'); await t.send('Emulation.setDeviceMetricsOverride', { width: 600, height: 600, deviceScaleFactor: 1, mobile: false })
await t.send('Page.navigate', { url: 'data:text/html,' + encodeURIComponent(`<!doctype html><body style="margin:0;height:5000px">${box('free', '')}${box('kept', 'overscroll-behavior:contain')}${box('none', 'overscroll-behavior-y:none')}`) }); await sleep(700)
const ev = async e => (await t.send('Runtime.evaluate', { expression: e, returnByValue: true })).result.value
const where = async () => JSON.parse(await ev(`JSON.stringify([Math.round(scrollY),...['free','kept','none'].map(i=>Math.round(document.getElementById(i).scrollTop))])`)).join()
const reset = () => ev(`scrollTo(0,0);for(const i of ['free','kept','none'])document.getElementById(i).scrollTop=0;1`)
const wheel = (y, d, turn = 0) => t.send('Input.dispatchMouseEvent', { type: 'mouseWheel', x: 200, y, deltaX: 0, deltaY: d, turn })
const check = async (what, want) => { const is = await where(); if (is === want) console.log('ok', what); else { fails++; console.log(`FAIL ${what}: ${is} instead of ${want}`) } }
await wheel(50, 120); await check('a box scrolls', '0,120,0,0')
await wheel(50, 120); await wheel(50, 120); await check('and keeps the turn at its end', '0,200,0,0')
await sleep(450); await wheel(50, 120); await check('after a rest the page goes on', '120,200,0,0')
await wheel(50, 50); await check('and keeps the turn, whatever is under the mouse', '170,200,0,0')
await sleep(450); await reset(); for (let i = 0; i < 3; i++) await wheel(150, 120); await sleep(450); await wheel(150, 120); await check('contain: the page stays', '0,0,200,0')
await sleep(450); await reset(); for (let i = 0; i < 3; i++) await wheel(250, 120); await sleep(450); await wheel(250, 120); await check('none: the page stays', '0,0,0,200')
await sleep(450); await reset(); for (let i = 0; i < 3; i++) await wheel(50, 120, 7); await sleep(450); await wheel(50, 120, 7); await check('a numbered turn goes on however late it comes', '0,200,0,0')
await wheel(50, 120, 8); await check('and the next one is another', '120,200,0,0')
c.stop(); console.log(`${fails} failed`); process.exit(fails)
