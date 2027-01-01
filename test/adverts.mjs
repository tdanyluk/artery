// Checks that pages get no adverts: a small list, a page on 127.0.0.1, and its adverts on localhost.
// usage: node test/adverts.mjs path/to/blood-browser.exe   (Node 22 or later; takes some seconds)
import { createServer } from 'node:http'; import { mkdtempSync, rmSync, writeFileSync } from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { start, sleep } from './cdp.mjs';

const asked = [], png = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==', 'base64');
const server = createServer((q, r) => {
  asked.push(`${q.headers.host.split(':')[0]}${q.url}`);
  const kind = q.url.endsWith('.js') ? 'text/javascript' : q.url.endsWith('.png') ? 'image/png' : 'text/html';
  r.writeHead(200, { 'content-type': kind, 'cache-control': 'no-store' });
  r.end(kind === 'image/png' ? png : kind !== 'text/html' ? 'window.advert = 1' : q.url.startsWith('/frame') ? '<p>advert' : page());
});
await new Promise(r => server.listen(0, r));
const port = server.address().port, home = `http://127.0.0.1:${port}/page`, other = `http://localhost:${port}`;
const page = () => `<!doctype html><title>page</title><script>window.seen = {}; const note = (k, v) => { seen[k] = v; }</script><p class="sponsor">advert<p class="text">text
<a id=go target=_blank rel=noopener href="/page?tab">tab</a>
<script src="${other}/ad.js" onload="note('script','load')" onerror="note('script','error')"></script>
<img src="${other}/ad.png" onload="note('image','load')" onerror="note('image','error')"><img src="/own.png" onload="note('own','load')">
<iframe src="${other}/frame" onload="note('frame','load')"></iframe><script>fetch('${other}/data').then(() => note('fetch', 'load'), () => note('fetch', 'error'))</script>`;
const folder = mkdtempSync(path.join(os.tmpdir(), 'adverts-')), list = path.join(folder, 'list.txt');
writeFileSync(list, '! for the test\n== hosts\nlocalhost\n== rules\n== plain\n\n== hide\n.sponsor\n== sites\n== end\n');

let bad = 0; const check = (name, good, more) => { if (!good) bad++; console.log(good ? 'ok  ' : 'FAIL', name, good ? '' : JSON.stringify(more)); };
const b = await start(process.argv[2], {}, true), p = await b.open(), made = [];
b.on.push(m => { if (m.method === 'Target.targetCreated') made.push(m.params.targetInfo.targetId); });
const ask = async (e, t = p) => (await t.send('Runtime.evaluate', { expression: e, returnByValue: true })).result.value;
const visit = async () => { asked.length = 0; await p.send('Page.navigate', { url: home }); await sleep(1500); return { seen: await ask('window.seen'), shown: await ask(`getComputedStyle(document.querySelector('.sponsor')).display`), ads: asked.filter(x => x.startsWith('localhost')) }; };
const block = params => b.send('Blood.setBlocking', { list, ...params });

let r = await visit(); check('without the command everything comes', r.ads.length === 4 && r.shown === 'block' && r.seen.script === 'load', r);
await block({ on: true, except: [] });
const fresh = await b.open(); asked.length = 0; await fresh.send('Page.navigate', { url: home }); await sleep(1500);
r = { seen: await ask('window.seen', fresh), ads: asked.filter(x => x.startsWith('localhost')), shown: await ask(`getComputedStyle(document.querySelector('.sponsor')).display`, fresh), text: await ask(`getComputedStyle(document.querySelector('.text')).display`, fresh) };
check('no advert is asked for', r.ads.length === 0 && r.seen.script === 'error' && r.seen.image === 'error' && r.seen.fetch === 'error' && r.seen.own === 'load', r);
check('the frame of one is empty and loads', r.seen.frame === 'load', r); check('what is left of one is hidden', r.shown === 'none' && r.text === 'block', r);
await b.send('Target.setDiscoverTargets', { discover: true }); made.length = 0; asked.length = 0;
await ask(`document.getElementById('go').click()`, fresh); await sleep(2000);
check('a tab that a link opens gets none either', asked.some(x => x.includes('?tab')) && !asked.some(x => x.startsWith('localhost')), { asked, made });
await block({ on: true, except: ['127.0.0.1'] }); asked.length = 0; await fresh.send('Page.reload'); await sleep(1500);
check('a site with an exception has them again', asked.filter(x => x.startsWith('localhost')).length === 4 && await ask(`getComputedStyle(document.querySelector('.sponsor')).display`, fresh) === 'block', asked);
await block({ on: true, except: [] }); asked.length = 0; await fresh.send('Page.reload'); await sleep(1500);
check('and loses them again', !asked.some(x => x.startsWith('localhost')) && await ask(`getComputedStyle(document.querySelector('.sponsor')).display`, fresh) === 'none', asked);
await block({ on: false }); asked.length = 0; await fresh.send('Page.reload'); await sleep(1500);
check('switched off, everything comes', asked.filter(x => x.startsWith('localhost')).length === 4, asked);
b.stop(); server.close(); server.closeAllConnections(); rmSync(folder, { recursive: true }); process.exit(bad ? 1 : 0);
