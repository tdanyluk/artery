// Styles that look at what is typed into a box, and pictures whose connection breaks.
import http from 'node:http'
import { start, sleep } from './cdp.mjs'
let fails = 0; const check = (what, ok, is) => { if (ok) console.log('ok', what); else { fails++; console.log(`FAIL ${what}: ${JSON.stringify(is)}`) } }
const PNG = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==', 'base64')
const asked = {}, page = `<!doctype html><style>b,i{display:none}form:has(textarea:not(:placeholder-shown)) b{display:block}input:valid+i{display:block}</style>
<form><textarea id=t placeholder=Ask></textarea><b id=send>Send</b><input id=n required placeholder=Name><i id=good>good</i></form><img id=two src=/lost2.png><img id=all src=/lost9.png><img id=none src=/none.png>`
const site = http.createServer((q, r) => {
  const n = asked[q.url] = (asked[q.url] ?? 0) + 1, lost = q.url.match(/lost(\d)/)
  if (lost && n <= +lost[1]) return q.socket.destroy()
  if (lost) { r.writeHead(200, { 'Content-Type': 'image/png' }); return r.end(PNG) }
  r.writeHead(q.url === '/' ? 200 : 404, { 'Content-Type': 'text/html' }); r.end(q.url === '/' ? page : 'no')
}).listen(0, '127.0.0.1'); await new Promise(ok => site.once('listening', ok))
const c = await start(process.argv[2] ?? 'engine/out/blood-browser.exe', {}, true), t = await c.open()
const end = () => { c.stop(); console.log(`${fails} failed`); process.exit(fails) }
setTimeout(() => { check('in time', false, 'timed out'); end() }, 25000)
const ev = async e => (await t.send('Runtime.evaluate', { expression: e, returnByValue: true })).result.value
const shown = id => ev(`getComputedStyle(document.getElementById('${id}')).display==='block'`)
await t.send('Page.navigate', { url: `http://127.0.0.1:${site.address().port}/` }); await sleep(1500)
check('an empty box shows its placeholder', !await shown('send') && !await shown('good'))
await ev(`document.getElementById('t').focus()`); await t.send('Input.insertText', { text: 'hello' })
check('typing takes it away', await shown('send'))
await ev(`document.getElementById('t').value=''`); check('a script that empties the box brings it back', !await shown('send'))
await ev(`document.getElementById('n').value='x'`); check('a required box that was filled in is valid', await shown('good'))
await ev(`document.forms[0].reset()`); check('a reset empties it', !await shown('good'))
check('a picture lost twice comes', await ev(`document.getElementById('two').naturalWidth`) === 1, asked)
check('three tries, then it stays away', asked['/lost9.png'] >= 3 && asked['/lost9.png'] <= 6, asked)
check('a "not found" is asked for once', asked['/none.png'] === 1, asked)
end()
