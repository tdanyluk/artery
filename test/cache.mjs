// Checks the cache on disk: what it keeps for the next start, what it never writes, and that broken files don't count.
// usage: node test/cache.mjs engine.exe   (some seconds)
import { readdirSync, readFileSync, writeFileSync } from 'node:fs'; import path from 'node:path';
import { start, sleep } from './cdp.mjs'; import { site, folder, drop, checks, visit } from './site.mjs';

const exe = process.argv[2] ?? 'dist/engine/blood-browser.exe', { check, end } = checks(), dir = folder('cache');
const file = (type, body, head = {}) => (q, s) => { s.writeHead(200, { 'content-type': type, 'cache-control': 'max-age=3600', ...head }); s.end(body); };
const color = 'getComputedStyle(document.body).color';
const s = await site({
  '/': '<!doctype html><title>Plain</title><link rel=stylesheet href=/a.css><body>x<script src=/a.js></script>',
  '/mine': (q, a) => { a.writeHead(200, { 'content-type': 'text/html', 'set-cookie': 'secretname=1; Path=/with', 'cache-control': 'max-age=3600' }); a.end('<title>Mine</title>'); },
  '/with/': '<!doctype html><title>With</title><link rel=stylesheet href=/with/b.css><body>x',
  '/a.css': file('text/css', 'body{color:rgb(1,2,3)}'), '/with/b.css': file('text/css', 'body{color:rgb(4,5,6)}'),
  '/a.js': file('text/javascript', 'window.ran="from the script"'), '/own.js': file('text/javascript', 'window.own=1', { 'cache-control': 'private, max-age=3600' }),
});
const run = async (env, work) => { const c = await start(exe, { BLOOD_BROWSER_CACHE_DIR: '', ...env }, true); try { await work(c); await sleep(300); } finally { c.stop(); await new Promise(r => c.e.once('exit', r)); } };
const plain = async c => { const t = await visit(c, `${s.base}/`); return await t.until(`${color}==='rgb(1, 2, 3)' && window.ran==='from the script'`); };
const on = { BLOOD_BROWSER_CACHE_DIR: dir }, files = () => readdirSync(dir), texts = () => files().map(f => readFileSync(path.join(dir, f), 'latin1'));

await run({}, plain); check('nothing is written without the variable', files().length === 0);
await run(on, async c => { check('the page is right', await plain(c)); });
check('style and script are on disk', texts().filter(t => /a\.(css|js)/.test(t)).length === 2 && files().every(f => f.endsWith('.response')), files().join(' '));
const before = { ...s.asked };
await run(on, async c => { check('the next start shows it', await plain(c)); });
check('without asking again', s.asked['/a.css'] === before['/a.css'] && s.asked['/a.js'] === before['/a.js']);
await run(on, async c => {
  const t = await visit(c, `${s.base}/mine`); await t.until(`document.title==='Mine'`);
  await t.send('Page.navigate', { url: `${s.base}/with/` }); check('a page with a cookie is right', await t.until(`${color}==='rgb(4, 5, 6)'`));
  await t.js(`fetch('/own.js').then(r=>r.text())`); await t.js(`fetch('/a.js?login',{headers:{authorization:'Basic eDp5'}}).then(r=>r.text())`);
});
check('nothing with cookies, a login or for one person is on disk', !texts().some(t => /secretname|b\.css|own\.js|login|\/mine/.test(t)));
for (const [what, harm] of [['cut', b => b.subarray(0, b.length - 5)], ['changed', b => { b[b.length - 3] ^= 1; return b; }], ['empty', () => Buffer.alloc(0)], ['filled with noise', b => Buffer.alloc(b.length, 0xfe)]]) {
  for (const f of files()) writeFileSync(path.join(dir, f), harm(readFileSync(path.join(dir, f))));
  const asked = s.asked['/a.css']; await run(on, async c => { check(`files that are ${what}: the page is right`, await plain(c)); }); check('and its parts are asked for again', s.asked['/a.css'] === asked + 1);
}
const was = files().length; await run({}, plain); check('a window without the variable leaves the folder alone', files().length === was);
s.stop(); await drop(dir); end();
