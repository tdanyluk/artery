// Checks Blood.getProfile and Blood.setProfile: what an engine tells, and that the next one goes on from there.
// usage: node test/profile.mjs engine.exe   (some seconds)
import { start, sleep } from './cdp.mjs'; import { site, checks, visit } from './site.mjs';

const exe = process.argv[2] ?? 'dist/engine/blood-browser.exe', { check, end } = checks();
const s = await site({ '/': '<!doctype html><title>P</title>' });
const put = v => `new Promise((ok,no)=>{const q=indexedDB.open('db',1);q.onupgradeneeded=()=>q.result.createObjectStore('s');q.onerror=no;q.onsuccess=()=>{const t=q.result.transaction('s','readwrite');t.objectStore('s').put(${v},'k');t.oncomplete=()=>{q.result.close();ok(true)}}})`;
const got = `new Promise((ok,no)=>{const q=indexedDB.open('db',1);q.onupgradeneeded=()=>{q.transaction.abort();ok('none')};q.onerror=()=>ok('none');q.onsuccess=()=>{const r=q.result.transaction('s').objectStore('s').get('k');r.onsuccess=()=>{q.result.close();ok(r.result)}}})`;
const names = p => Object.keys(p).sort().join(' ');
/** Ask until `part` comes, as the window does. */
const wait = async (c, since, part) => { for (let i = 0; i < 40; i++) { const p = await c.send('Blood.getProfile', { since }); if (part in p) return p; await sleep(50); } return {}; };

let c = await start(exe, {}, true), t = await visit(c, `${s.base}/`), whole;
try {
  const first = await c.send('Blood.getProfile'); check('at first all of it comes', names(first) === 'cookies databases mark storage');
  check('then the mark alone', names(await c.send('Blood.getProfile', { since: first.mark })) === 'mark');
  await t.js(`document.cookie='stays=1; max-age=9999'`); let p = await wait(c, first.mark, 'cookies');
  check('a cookie moves the mark', p.mark > first.mark && p.cookies?.length === 1 && !p.storage && !p.databases, names(p)); let mark = p.mark;
  await t.js(`document.cookie='goes=1'`); await sleep(300); check('a cookie of the session does not', names(await c.send('Blood.getProfile', { since: mark })) === 'mark');
  await t.js(`localStorage.a='one'`); p = await wait(c, mark, 'storage'); check('localStorage does', p.storage?.[0]?.[1]?.a === 'one' && !p.cookies); mark = p.mark;
  await t.js(put('{n:7}')); p = await wait(c, mark, 'databases'); check('IndexedDB does', p.databases?.length === 1 && p.databases[0].name === 'db', names(p));
  const from = performance.now(); for (let i = 0; i < 50; i++) await c.send('Blood.getProfile', { since: p.mark }); console.log(`INFO asking: ${((performance.now() - from) / 50).toFixed(2)} ms`);
  whole = await c.send('Blood.getProfile'); const old = await c.send('Blood.getStorage'); check('Blood.getStorage still answers', old.storage?.[0]?.[1]?.a === 'one');
} finally { c.stop(); }

c = await start(exe, {}, true);
try {
  const { mark } = await c.send('Blood.setProfile', { cookies: whole.cookies, storage: whole.storage, databases: whole.databases });
  check('what was given is not told again', names(await c.send('Blood.getProfile', { since: mark })) === 'mark');
  t = await visit(c, `${s.base}/`); await t.until(`document.title==='P'`);
  check('the next engine has the cookie', await t.js('document.cookie') === 'stays=1', await t.js('document.cookie'));
  check('and localStorage', await t.js('localStorage.a') === 'one'); check('and IndexedDB', (await t.js(got))?.n === 7);
  await c.send('Blood.setProfile', { cookies: [5, {}], storage: [['x']], databases: [{ origin: 'null', body: 'x' }] });
  const p = await c.send('Blood.getProfile'); check('nonsense is left out', !p.cookies.length && !p.storage.length && !p.databases.length);
} finally { c.stop(); }
s.stop(); end();
