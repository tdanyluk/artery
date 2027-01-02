// Checks that page JavaScript can't make the engine unresponsive.
// usage: node test/hang.mjs path/to/blood-browser.exe   (Node 22 or later; takes about half a minute)
// HANG_MS: how long an answer may take, 250 by default.
import { spawn } from 'node:child_process';
import { flags } from './cdp.mjs';
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import net from 'node:net';
import path from 'node:path';

const LIMIT = +(process.env.HANG_MS ?? 250);
const sleep = ms => new Promise(r => setTimeout(r, ms)), now = () => performance.now();
const within = (p, ms) => { let t; return Promise.race([p, new Promise((_, no) => { t = setTimeout(() => no(new Error(`nothing in ${ms} ms`)), ms); })]).finally(() => clearTimeout(t)); };
const doc = (title, body) => `<!doctype html><title>${title}</title><body style="margin:0"><button id=b style="width:200px;height:50px">b</button>${body}`;
const script = s => `<script>${s}</script>`;
const busy = 'const busy=ms=>{const e=performance.now()+ms;while(performance.now()<e);};';
// Pages that never give the thread back. Each starts a moment after it has loaded, or on an event.
const stuck = {
  loop: script('setTimeout(()=>{while(true){}},80)'),
  inline: script('while(true){}'),
  jit: script('setTimeout(()=>{const a=new Float64Array(1e6).fill(1);let s=0;for(;;){for(let i=0;i<a.length;i++)s+=a[i]*1.5;}},80)'),
  calls: script('setTimeout(()=>{const f=n=>n<2?n:f(n-1)+f(n-2);f(60)},80)'),
  caught: script('setTimeout(()=>{for(;;){try{while(true){}}catch(e){}finally{}}},80)'),
  promises: script('setTimeout(()=>{(function f(){Promise.resolve().then(f)})()},80)'),
  microtasks: script(`${busy}setTimeout(()=>{(function f(){busy(10);queueMicrotask(f)})()},80)`),
  frames: script('requestAnimationFrame(()=>requestAnimationFrame(()=>{while(true){}}))'),
  interval: script("setInterval(()=>{localStorage.beat=+(localStorage.beat??0)+1;while(true){}},20)"),
  request: script("setTimeout(()=>{const x=new XMLHttpRequest();x.open('GET','/never',false);try{x.send()}catch(e){}while(true){}},80)"),
  regex: script("setTimeout(()=>{/^(a+)+$/.test('a'.repeat(50)+'b')},80)"),
  wasm: script("setTimeout(()=>{const i=new WebAssembly.Instance(new WebAssembly.Module(new Uint8Array([0,97,115,109,1,0,0,0,1,4,1,96,0,0,3,2,1,0,7,5,1,1,102,0,0,10,9,1,7,0,3,64,12,0,11,11])));i.exports.f()},80)"),
  natives: script("setTimeout(()=>{const a=Array.from({length:3e5},(_, i)=>(i*7919)%3e5);for(;;)a.slice().sort((x,y)=>x-y)},80)"),
  strings: script("setTimeout(()=>{let s='ab'.repeat(5e5);for(;;)s.split('').reverse().join('').replace(/a/g,'c')},80)"),
  nested: script("setTimeout(()=>{const n=300,a=new Float64Array(n*n).fill(1),c=new Float64Array(n*n);for(;;)for(let i=0;i<n;i++)for(let j=0;j<n;j++){let t=0;for(let k=0;k<n;k++)t+=a[i*n+k]*a[k*n+j];c[i*n+j]=t}},80)"),
  generator: script("setTimeout(()=>{function*g(){for(;;)yield 1}let t=0;for(const x of g())t+=x},80)"),
  layout: script("setTimeout(()=>{for(;;){b.style.width=(b.offsetWidth%300+1)+'px'}},80)"),
  growing: script("setTimeout(()=>{for(;;){const d=document.createElement('p');d.textContent='x';document.body.append(d);document.body.offsetHeight}},80)"),
  frame: "<iframe srcdoc=\"<script>setTimeout(()=>{while(true){}},80)</scr" + "ipt>\"></iframe>",
  worker: script("new Worker(URL.createObjectURL(new Blob(['while(true){}'])))"),
  click: script("b.onclick=()=>{while(true){}}"),
  key: script("onkeydown=()=>{while(true){}}"),
};
const pages = {
  '/ok': doc('OK', ''),
  '/work': doc('work', script(`${busy}setTimeout(()=>{busy(500);document.title='done'},150)`)),
  '/move': doc('move', script(`${busy}onmousemove=()=>{busy(300);document.title='done'}`)),
  '/crowd': doc('crowd', script(`document.cookie='a=1';${busy}for(let i=0;i<6;i++){(function f(){busy(15);setTimeout(f,0)})()}for(let i=0;i<6;i++)fetch('/drip?'+i).then(r=>r.text()).catch(()=>{})`)),
  '/promises': doc('promises', script(`document.cookie='a=1';${busy}for(let i=0;i<20;i++)(function f(){busy(5);fetch('/ok').then(r=>r.text()).then(f)})()`)),
  '/anim': doc('anim', `<div id=d style="width:400px;height:300px"></div>${script(`${busy}let n=0;(function f(){n++;d.style.background='rgb('+(n*40)%256+',9,90)';busy(20);requestAnimationFrame(f)})();for(let i=0;i<4;i++)(function t(){busy(10);setTimeout(t,0)})()`)}`),
  '/scripts': doc('scripts', script(busy) + Array(40).fill(script('busy(50)')).join('')),
};
for (const [k, v] of Object.entries(stuck)) pages[`/stuck/${k}`] = doc(k, v);
const site = createServer((q, s) => {
  const p = q.url.split('?')[0];
  if (p === '/never') return;
  if (p === '/drip') { let n = 0; const t = setInterval(() => { s.write('x'.repeat(2000)); if (++n > 400) { clearInterval(t); s.end(); } }, 5); s.on('close', () => clearInterval(t)); return; }
  s.setHeader('content-type', 'text/html'); s.end(pages[p] ?? '');
});
await new Promise(r => site.listen(0, '127.0.0.1', r));
const base = `http://127.0.0.1:${site.address().port}`;
const probe = net.createServer(); await new Promise(r => probe.listen(0, '127.0.0.1', r));
const port = probe.address().port; await new Promise(r => probe.close(r));

const token = randomBytes(16).toString('hex');
const engine = spawn(path.resolve(process.argv[2]), ['serve', '--cdp', '--port', `${port}`, '--allow-private-networks', ...flags], { env: { ...process.env, BLOOD_BROWSER_TOKEN: token }, stdio: 'ignore' });
const began = now();
let failed = 0;
const check = (what, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what}: ${more}`); };
const finish = () => { engine.kill(); site.close(); site.closeAllConnections(); console.log(`${failed} failed, ${((now() - began) / 1000).toFixed(0)} s`); process.exit(failed ? 1 : 0); };
setTimeout(() => { check('finished in time', false, 'stopped after 55 s'); finish(); }, 55000);

const dial = () => new Promise(r => { const w = new WebSocket(`ws://127.0.0.1:${port}/?token=${token}`); w.onopen = () => r(w); w.onerror = () => setTimeout(() => r(null), 100); });
let ws; for (let i = 0; !ws && i < 100; i++) ws = await dial();
if (!ws) { check('engine answers', false); finish(); }
let id = 0; const waiting = new Map(), sessions = new Map(); let twice = 0;
const send = (method, params = {}, sessionId) => new Promise((ok, no) => { waiting.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, sessionId })); });
ws.onmessage = e => {
  const m = JSON.parse(e.data);
  if (!m.id) { sessions.get(m.sessionId)?.(m); return; }
  const w = waiting.get(m.id); waiting.delete(m.id);
  if (!w) { twice++; return; }
  m.error ? w.no(new Error(m.error.message)) : w.ok(m.result);
};
/** A new tab. `event(f)` waits for the next event for which `f` holds. */
const tab = async at => {
  const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const heard = [], hooks = new Set(), t = { targetId, heard, frames: 0, send: (m, p) => send(m, p, sessionId) };
  sessions.set(sessionId, m => {
    if (m.method === 'Page.screencastFrame') { t.frames++; t.send('Page.screencastFrameAck', { sessionId: m.params.sessionId }).catch(() => {}); return; }
    heard.push(m); for (const h of hooks) if (h.f(m)) { hooks.delete(h); h.ok(m); }
  });
  t.event = f => new Promise(ok => hooks.add({ f, ok }));
  t.shown = url => t.event(m => m.method === 'Page.frameNavigated' && !m.params.frame.parentId && m.params.frame.url === url);
  t.js = async x => (await t.send('Runtime.evaluate', { expression: x, returnByValue: true })).result.value;
  t.mouse = (type, more) => t.send('Input.dispatchMouseEvent', { type, x: 50, y: 25, ...more });
  t.close = () => send('Target.closeTarget', { targetId }).catch(() => {});
  await t.send('Page.enable'); await t.send('Runtime.enable');
  if (at) { const there = t.shown(base + at); t.send('Page.navigate', { url: base + at }).catch(() => {}); await within(there, 5000); }
  return t;
};
/** Make the page of `t` stuck. */
const hang = async (t, kind) => {
  await sleep(kind === 'inline' || kind === 'click' || kind === 'key' ? 150 : 350);
  if (kind === 'click') { t.mouse('mousePressed', { button: 'left', buttons: 1, clickCount: 1 }).catch(() => {}); t.mouse('mouseReleased', { button: 'left', clickCount: 1 }).catch(() => {}); await sleep(200); }
  if (kind === 'key') { t.send('Input.dispatchKeyEvent', { type: 'keyDown', key: 'a', text: 'a' }).catch(() => {}); await sleep(200); }
};
const time = async (f, most = 6500) => { const t = now(); try { const value = await within(f(), most); return { ms: Math.round(now() - t), value }; } catch (e) { return { ms: Math.round(now() - t), error: e.message }; } };
const quick = (what, r, limit = LIMIT) => check(what, !r.error && r.ms <= limit, `${r.ms} ms${r.error ? `, ${r.error}` : ''}`);
const test = f => f().catch(e => check(f.name || 'a test', false, e.message));

/** Leave a stuck page by `Page.navigate`. */
const leave = async kind => {
  const t = await tab(`/stuck/${kind}`); await hang(t, kind);
  t.heard.length = 0;
  const url = `${base}/ok?${kind}`, there = t.shown(url);
  const r = await time(() => { t.send('Page.navigate', { url }).catch(() => {}); return there; });
  if (!r.error) {
    const title = await time(() => t.js('document.title')); r.ms += title.ms; if (title.value !== 'OK') r.error = 'the new page does not answer';
    // The tabs share localStorage, and only this page counts there.
    if (kind === 'interval') { const beat = await t.js('localStorage.beat'); await sleep(150); if (await t.js('localStorage.beat') !== beat) r.error = 'the old page still runs'; }
    const said = t.heard.slice(t.heard.findIndex(m => m.method === 'Page.frameNavigated')).find(m => m.method === 'Runtime.exceptionThrown');
    if (said) r.error = 'the new page got an error of the old one';
  }
  quick(`leave a page that is stuck: ${kind}`, r); await t.close();
};
const back = async () => {
  const t = await tab('/ok'); let there = t.shown(`${base}/stuck/loop`); t.send('Page.navigate', { url: `${base}/stuck/loop` }).catch(() => {}); await within(there, 5000);
  const h = await t.send('Page.getNavigationHistory'); await hang(t, 'loop'); there = t.shown(`${base}/ok`);
  quick('go back from a stuck page', await time(() => { t.send('Page.navigateToHistoryEntry', { entryId: h.entries[h.currentIndex - 1].id }).catch(() => {}); return there; })); await t.close();
};
const reload = async () => {
  const t = await tab('/stuck/loop'); await hang(t, 'loop'); const there = t.shown(`${base}/stuck/loop`);
  quick('reload a stuck page', await time(() => { t.send('Page.reload').catch(() => {}); return there; })); await t.close();
};
const close = async () => {
  await send('Target.setDiscoverTargets', { discover: true }); const gone = new Map(); sessions.set(undefined, m => { if (m.method === 'Target.targetDestroyed') gone.get(m.params.targetId)?.(); });
  for (const how of ['Page.close', 'Target.closeTarget']) {
    const t = await tab('/stuck/click'); await hang(t, 'click');
    const over = new Promise(r => gone.set(t.targetId, r));
    quick(`close a stuck page with ${how}`, await time(() => { (how === 'Page.close' ? t.send(how) : send(how, { targetId: t.targetId })).catch(() => {}); return over; }));
  }
};
/** The longest of the answers that come during `ms`. */
const answers = async (t, ms) => { const all = []; for (const end = now() + ms; now() < end;) { all.push((await time(() => t.send('Page.getNavigationHistory'))).ms); await sleep(20); } all.sort((a, b) => a - b); return { ms: all.at(-1), median: all[all.length >> 1], count: all.length }; };
const fair = async (at, ms) => {
  const t = await tab(at); const r = await answers(t, ms);
  check(`answers while a page is busy: ${at}`, r.ms <= LIMIT, `slowest of ${r.count} ${r.ms} ms, median ${r.median} ms`); await t.close();
};
const scripts = async () => {
  const t = await tab(), all = []; t.send('Page.navigate', { url: `${base}/scripts` }).catch(() => {});
  for (const end = now() + 2500; now() < end;) { all.push((await time(() => t.send('Page.getNavigationHistory'))).ms); await sleep(20); }
  check('answers while many scripts run one after the other', Math.max(...all) <= LIMIT, `slowest of ${all.length} ${Math.max(...all)} ms`); await t.close();
};
const pictures = async () => {
  const t = await tab('/anim'); await t.send('Page.startScreencast', { format: 'jpeg', quality: 80, maxFramesInFlight: 2 }); await sleep(300);
  const from = t.frames; await sleep(3000); check('pictures of a busy page', t.frames - from >= 9, `${((t.frames - from) / 3).toFixed(1)} a second`); await t.close();
};
/** What must go on as before: a script that ends by itself, while commands wait that don't leave the page. */
const kept = async () => {
  let t = await tab('/work'); await sleep(250); t.send('Page.navigate', { url: `${base}/work#there` }).catch(() => {}); t.mouse('mouseMoved').catch(() => {}); await sleep(700);
  check('a long script survives a jump within the page', await t.js('document.title') === 'done', await t.js('document.title')); await t.close();
  t = await tab('/move'); for (let i = 0; i < 3; i++) t.mouse('mouseMoved', { x: 60 + i }).catch(() => {}); await sleep(1300);
  check('a slow handler survives more input', await t.js('document.title') === 'done', await t.js('document.title')); await t.close();
};
const order = async () => {
  const t = await tab('/crowd'), got = [];
  await Promise.all(Array.from({ length: 30 }, (_, i) => t.send('Runtime.evaluate', { expression: `(window.o??=[]).push(${i})`, returnByValue: true }).then(r => got.push(r.result.value))));
  const seen = await t.js('o.join()'), want = Array.from({ length: 30 }, (_, i) => i).join();
  check('commands keep their order, one answer each', seen === want && got.join() === got.toSorted((a, b) => a - b).join() && !twice, `${got.length} answers`); await t.close();
};
/** One page stays stuck: others go on, and it comes back by itself. Its next scripts have their full time again. */
const limits = async () => {
  const t = await tab('/stuck/click'), other = await tab('/ok'); await hang(t, 'click');
  const freed = time(() => t.js('1+1'), 24000); const r = await answers(other, 1500), v = await time(() => send('Browser.getVersion'));
  check('another page answers meanwhile', r.ms <= LIMIT, `slowest ${r.ms} ms`); quick('the browser answers meanwhile', v);
  const back = await freed; check('an endless click handler ends by itself', back.value === 2 && back.ms < 23000, `${back.ms} ms${back.error ? `, ${back.error}` : ''}`);
  check('a slow script after it finishes', await t.js("{const e=performance.now()+6000;while(performance.now()<e);'done'}") === 'done');
  await t.close(); await other.close();
};

const slow = test(limits), kinds = Object.keys(stuck);
while (kinds.length) await Promise.all(kinds.splice(0, 5).map(kind => test(() => leave(kind))));
await Promise.all([back, reload, close, kept].map(test));
for (const f of [order, scripts, pictures, () => fair('/crowd', 1500), () => fair('/promises', 1500)]) await test(f);
await slow;
finish();
