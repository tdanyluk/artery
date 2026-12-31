// Checks that a name which takes long to look up holds up nobody else: the page goes on, and the next one comes.
// usage: node names.mjs engine.exe   (some seconds). Windows looks for a PC of that name in the local network, which takes seconds.
import { createServer } from 'node:http'; import { start, sleep, now } from './cdp.mjs';

const exe = process.argv[2] ?? 'dist/engine/blood-browser.exe', NOBODY = 'artery-no-such-pc', LIMIT = 700; let fails = 0;
const PAGE = `<!doctype html><title>...</title><script>
document.cookie = 'a=1'; let worst = 0, n = 0;
setTimeout(() => { for (let i = 0; i < 6; i++) new Image().src = 'http://${NOBODY}' + i + '/x.png'; }, 100);
(async function f() { const t = performance.now(); await fetch('/ok?' + n).then(r => r.text()); document.cookie; worst = Math.max(worst, performance.now() - t); if (++n < 60) setTimeout(f, 15); else document.title = 'worst ' + Math.round(worst); })();
</script>`;
const site = createServer((q, s) => { s.setHeader('content-type', 'text/html'); s.setHeader('cache-control', 'no-store'); s.end(q.url === '/' ? PAGE : '<title>OK</title>'); });
await new Promise(r => site.listen(0, '127.0.0.1', r)); const base = `http://127.0.0.1:${site.address().port}`;
const say = (what, ok, more) => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what}: ${more}`); };
const c = await start(exe, {}, true);

/** A tab on the page, 250 ms after it asked for the names. */
const open = async () => { const t = await c.open(); await t.send('Page.enable'); await t.send('Page.navigate', { url: `${base}/` }); await sleep(350); return t; };
const stays = async () => {
  const t = await open(); let title = '';
  for (let i = 0; i < 150 && !title.startsWith('worst'); i++) { await sleep(100); title = (await t.send('Runtime.evaluate', { expression: 'document.title', returnByValue: true })).result.value; }
  const ms = +title.slice(6); say('the page goes on', ms > 0 && ms < LIMIT, `slowest request ${ms} ms`);
};
const leaves = async () => {
  const t = await open(), from = now(); await t.send('Page.navigate', { url: `${base}/ok` });
  const title = (await t.send('Runtime.evaluate', { expression: 'document.title', returnByValue: true })).result.value, ms = Math.round(now() - from);
  say('the next page comes', title === 'OK' && ms < LIMIT, `${ms} ms, title ${title}`);
};
await stays(); await leaves(); await leaves();
c.stop(); console.log(`${fails} failed`); process.exit(fails ? 1 : 0);
