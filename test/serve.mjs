// Checks everything Artery uses from `blood-browser serve --cdp`, without the window.
// usage: node test/serve.mjs path/to/blood-browser.exe   (Node 22 or later)
import { spawn } from 'node:child_process';
import { flags } from './cdp.mjs';
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import net from 'node:net';
import path from 'node:path';

const sleep = ms => new Promise(r => setTimeout(r, ms));
const pages = {
  '/': `<!doctype html><title>One</title><body style="margin:0;height:4000px">
<button style="position:absolute;left:0;top:0;width:200px;height:50px" onclick="document.title='clicked'">b</button>
<input id=i style="position:absolute;left:0;top:100px;width:200px;height:50px">
<a href="/two" style="position:absolute;left:0;top:200px;width:200px;height:50px;background:#cfc">two</a>`,
  '/two': '<!doctype html><title>Two</title><h1>Two</h1>',
  '/anim': `<!doctype html><title>Anim</title><body style="margin:0"><div id=b style="width:400px;height:300px"></div>
<script>let n=0;(function f(){n++;b.style.background='rgb('+(n*40)%256+','+(n*8)%256+',90)';requestAnimationFrame(f)})()</script>`,
};
const site = createServer((q, s) => { s.setHeader('content-type', 'text/html'); s.end(pages[q.url] ?? ''); });
await new Promise(r => site.listen(0, '127.0.0.1', r));
const base = `http://127.0.0.1:${site.address().port}`;
const probe = net.createServer(); await new Promise(r => probe.listen(0, '127.0.0.1', r));
const port = probe.address().port; await new Promise(r => probe.close(r));

const token = randomBytes(16).toString('hex');
const started = performance.now();
const engine = spawn(path.resolve(process.argv[2]), ['serve', '--cdp', '--port', `${port}`, '--allow-private-networks', ...flags],
  { env: { ...process.env, BLOOD_BROWSER_TOKEN: token }, stdio: ['ignore', 'inherit', 'inherit'] });
let failed = 0;
const check = (what, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what} ${more}`); };
const dial = t => new Promise((ok, no) => { const w = new WebSocket(`ws://127.0.0.1:${port}/?token=${t}`); w.onopen = () => ok(w); w.onerror = () => no(new Error('refused')); });

try {
  let ws;
  for (let i = 0; !ws && i < 100; i++) ws = await dial(token).catch(() => sleep(100));
  check('engine answers', !!ws, `${Math.round(performance.now() - started)} ms`);
  if (!ws) throw new Error('no connection');
  check('a wrong token is refused', await dial('wrong').then(() => false, () => true));

  let id = 0, session, frames = 0, frame;
  const waiting = new Map();
  const send = (method, params = {}, to = session) => new Promise((ok, no) => {
    waiting.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, ...(to ? { sessionId: to } : {}) }));
  });
  ws.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.id) { const w = waiting.get(m.id); waiting.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); }
    else if (m.method === 'Page.screencastFrame') { frames++; frame = m.params; send('Page.screencastFrameAck', { sessionId: m.params.sessionId }).catch(() => {}); }
  };
  const js = async expression => (await send('Runtime.evaluate', { expression, returnByValue: true })).result.value;
  const until = async (expression, ms = 8000) => { const end = Date.now() + ms; while (Date.now() < end) { if (await js(expression).catch(() => false)) return true; await sleep(30); } return false; };
  const mouse = (type, x, y, more) => send('Input.dispatchMouseEvent', { type, x, y, ...more });
  const click = async (x, y) => { await mouse('mousePressed', x, y, { button: 'left', buttons: 1, clickCount: 1 }); await mouse('mouseReleased', x, y, { button: 'left', buttons: 0, clickCount: 1 }); };

  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  session = (await send('Target.attachToTarget', { targetId, flatten: true }, '')).sessionId;
  await send('Page.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 726, deviceScaleFactor: 1.5, mobile: false });
  await send('Page.startScreencast', { format: 'jpeg', quality: 90, maxFramesInFlight: 2 });
  await send('Page.navigate', { url: `${base}/` });
  check('page loads', await until(`document.title==='One'`));
  await sleep(500);
  check('pictures arrive', frames > 0 && Buffer.from(frame.data, 'base64').readUInt16BE(0) === 0xffd8, `${frames}`);
  await click(50, 25); check('click', await until(`document.title==='clicked'`));
  await click(50, 125);
  for (const c of 'hi') { await send('Input.dispatchKeyEvent', { type: 'keyDown', key: c, text: c }); await send('Input.dispatchKeyEvent', { type: 'keyUp', key: c }); }
  check('typing', await until(`document.getElementById('i').value==='hi'`));
  await mouse('mouseWheel', 600, 400, { deltaX: 0, deltaY: 300 }); check('scrolling', await until('scrollY>0'));
  await js('scrollTo(0,0)'); await sleep(200);
  await click(50, 225); check('link', await until(`document.title==='Two'`));
  const h = await send('Page.getNavigationHistory');
  await send('Page.navigateToHistoryEntry', { entryId: h.entries[h.currentIndex - 1].id }); check('back', await until(`document.title==='One'`));
  await send('Page.navigate', { url: `${base}/anim` }); await until(`document.title==='Anim'`); await sleep(500);
  const from = frames; await sleep(3000); console.log(`INFO animation: ${((frames - from) / 3).toFixed(1)} pictures/s`);
  check('animation streams', frames - from > 5);

  // Pictures in shared memory: never packed, and never more than there are blocks until one is given back.
  await send('Page.stopScreencast'); await sleep(200);
  const names = []; const plain = ws.onmessage;
  let packed = 0;
  ws.onmessage = e => { const m = JSON.parse(e.data); if (m.method === 'Page.screencastFrame') { if (m.params.data) packed++; else names.push(m.params.shared); } plain(e); };
  await send('Page.startScreencast', { shared: true, maxFramesInFlight: 2 }); await sleep(2000);
  const size = names[0] ?? {};
  check('shared pictures have their size', size.w === 1800 && size.h === 1089 && size.row === 7200 && size.size >= size.row * size.h && size.name?.length > 2, JSON.stringify(size));
  check('they stop when all memory is lent', names.length > 1 && names.length <= 8 && packed === 0, `${names.length}`);
  const before = names.length;
  for (const x of names.splice(0)) await send('Page.releasePicture', { name: x.name });
  await sleep(700); check('and go on when it is given back', names.length > 0, `${before} then ${names.length}`);
  await send('Page.stopScreencast'); for (const x of names.splice(0)) await send('Page.releasePicture', { name: x.name });
  const strip = await send('Page.captureScreenshot', { shared: true, clip: { x: 0, y: 0, width: 400, height: 300, scale: 1 } });
  check('strips are shared too', !strip.data && strip.shared?.w === 600 && strip.shared?.h === 450 && 'rows' in strip, JSON.stringify(strip.shared));
  ws.onmessage = plain;

  await js('localStorage.setItem("seen", "yes")'); await sleep(300);
  const kept = await send('Blood.getStorage', {}, '');
  check('a client can keep localStorage', kept.storage?.some(([o, x]) => o === base && x.seen === 'yes'), JSON.stringify(kept).slice(0, 120));
  check('and is told when nothing changed', !('storage' in await send('Blood.getStorage', { since: kept.mark }, '')));
  ws.close();
} catch (e) { check('no errors', false, e.message); }
engine.kill(); site.close(); site.closeAllConnections();
console.log(`${failed} failed`); process.exit(failed ? 1 : 0);
