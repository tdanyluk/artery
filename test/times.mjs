// Times our engine against headless Chrome the way Blood Browser's own benchmark does (engine/docs/BENCHMARKS.md):
// its small test pages, and real pages that are recorded once and replayed to both without the internet.
// usage: node test/times.mjs record | node test/times.mjs start|small-on|small-off|big-on|big-off|check engine.exe [rounds]
// -on and -off: with and without the pages' scripts. Everything runs without photos, as theirs did, and with them.
// Every number is added to .work/times.csv.
import { spawn } from 'node:child_process'; import { writeFileSync, appendFileSync, existsSync } from 'node:fs'; import path from 'node:path';
import { sleep, now } from './cdp.mjs'; import { ours, chrome, cold } from './browsers.mjs';

const HERE = import.meta.dirname, FILE = path.join(HERE, '../.work/pages.json'); // other people's pages: never committed
const SITES = ['www.google.com', 'www.youtube.com', 'en.wikipedia.org/wiki/Main_Page', 'www.amazon.com', 'github.com', 'www.bbc.com', 'edition.cnn.com', 'telex.hu'];
// Pages that don't give both browsers the same content (see "check"), so their times say nothing.
const SKIP = { 'small-on': ['gen/script/fetch-json'], 'big-off': ['www.google.com'], 'big-on': ['www.amazon.com', 'www.bbc.com', 'telex.hu'] };
const median = a => [...a].sort((x, y) => x - y)[a.length >> 1], NAMES = ['ours', 'Chrome'], MAKE = { ours, Chrome: chrome };
const [what, engine, times] = [process.argv[2], process.argv[3], +(process.argv[4] ?? 3)];
const CSV = path.join(HERE, '../.work/times.csv'), DAY = new Date().toISOString();
const small = what.startsWith('small') || what === 'start';
let photosNow = '';
if (!existsSync(CSV)) writeFileSync(CSV, 'time,pages,photos,measure,browser,part,unit,median,rounds\n');
// `part`: everything the browser runs, or only what draws the pages.
const save = (measure, n, part, unit, a) => appendFileSync(CSV, [DAY, what, photosNow, `"${measure}"`, n, part, unit, median(a).toFixed(2), a.map(x => x.toFixed(2)).join(' ')].join() + '\n');

// Opens a page over the internet and keeps every answer it got.
async function record(b, site) {
  const p = await b.open(), seen = new Map(), files = {}; let main = '';
  const keep = async (id, r) => { const a = await p.send('Network.getResponseBody', { requestId: id }).catch(() => null);
    if (a && r.url.startsWith('http')) files[r.url] = { type: r.headers['content-type'] ?? r.headers['Content-Type'] ?? r.mimeType, body: a.base64Encoded ? a.body : Buffer.from(a.body).toString('base64') }; };
  b.on.push(m => {
    if (m.sessionId !== p.session) return; const q = m.params;
    if (m.method === 'Network.responseReceived') { seen.set(q.requestId, q.response); if (q.type === 'Document' && !main) main = q.response.url; }
    if (m.method === 'Network.loadingFinished' && seen.has(q.requestId)) keep(q.requestId, seen.get(q.requestId));
  });
  await p.send('Network.enable', { maxTotalBufferSize: 2e8, maxResourceBufferSize: 5e7 }); await p.send('Page.navigate', { url: `https://${site}` }); await sleep(20000);
  console.log(`${site}: ${Object.keys(files).length} files, "${(await p.send('Runtime.evaluate', { expression: 'document.title' })).result.value}"`);
  return { site, main, files };
}

// The pages come from a process of their own, so serving them doesn't slow the measuring down.
async function serve(set) {
  const e = spawn(process.execPath, [path.join(HERE, 'replay.mjs'), set === 'small' ? 'small' : FILE], { stdio: ['ignore', 'pipe', 'inherit'] }); let s = '';
  for await (const d of e.stdout) { s += d; if (s.endsWith('\n')) break; }
  return { pages: JSON.parse(s).filter(p => (set === 'small' || SITES.includes(p.site)) && !SKIP[what]?.includes(p.site)), stop: () => e.kill() };
}

// Pages a second with eight at once.
async function many(b, pages, kind, scripts, repeat) {
  const left = Array.from({ length: repeat }, () => pages).flat(), n = left.length, from = now(); let bad = 0;
  await Promise.all(Array.from({ length: 8 }, async () => { while (left.length) await b.get(left.shift(), kind, scripts).catch(() => bad++); }));
  return { rate: n / ((now() - from) / 1000), bad };
}

// Highest memory and processor time while `work` runs: of all processes, and of those that only draw pages.
async function watch(pid, work) {
  const s = spawn('powershell.exe', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(HERE, 'family-memory.ps1'), `${pid}`]), rows = [];
  s.stdout.on('data', d => { for (const l of `${d}`.trim().split(/\r?\n/)) { const r = l.split(' ').map(Number); if (r.length === 4) rows.push(r); } });
  while (!rows.length) await sleep(50);
  const before = rows.at(-1); await work(); const n = rows.length; while (rows.length < n + 2) await sleep(50); s.kill();
  const top = i => Math.max(...rows.map(r => r[i])); return { all: top(0), pages: top(1), cpu: rows.at(-1)[2] - before[2], cpuPages: rows.at(-1)[3] - before[3] };
}

const line = (title, a, unit) => { for (const n of NAMES) save(title.trim(), n, 'everything', unit, a[n]); console.log(title.padEnd(46) + NAMES.map(n => `${n} ${median(a[n]).toFixed(1)} ${unit} (${a[n].map(x => x.toFixed(1)).join(', ')})`).join('   ')); };
async function both(work) { const out = {}; for (let i = 0; i < times; i++) for (const n of i % 2 ? NAMES : [...NAMES].reverse()) (out[n] ??= []).push(await work(n)); return out; }

async function speeds(pages, scripts, repeat, photos) {
  const kinds = { ours: ['html', 'markdown'], Chrome: ['html'] }, got = { html: {}, markdown: {} }; let bad = 0;
  await both(async n => { const b = await MAKE[n](engine, photos); await many(b, pages, 'html', scripts, 1);
    for (const k of kinds[n]) { const r = await many(b, pages, k, scripts, repeat); (got[k][n] ??= []).push(r.rate); bad += r.bad; }
    await b.stop(); });
  got.markdown.Chrome = got.html.Chrome; line('HTML from both, 8 at once', got.html, 'pages/s'); line('Markdown from ours, HTML from Chrome', got.markdown, 'pages/s'); console.log(`${bad} pages failed`);
}

async function memory(pages, scripts, repeat, photos) {
  for (const n of NAMES) { const b = await MAKE[n](engine, photos), r = await watch(b.pid, () => many(b, pages, 'html', scripts, repeat)); await b.stop();
    for (const [m, u, all, own] of [['Highest memory', 'MB', r.all, r.pages], ['Processor time', 's', r.cpu, r.cpuPages]]) { save(m, n, 'everything', u, [all]); save(m, n, 'only the engine', u, [own]); }
    console.log(`${n.padEnd(7)} everything: ${r.all} MB, ${r.cpu.toFixed(1)} s of processor   only the engine: ${r.pages} MB, ${r.cpuPages.toFixed(1)} s`); }
}

async function pictures(pages, scripts, photos) {
  const each = {}; await both(async n => { const b = await MAKE[n](engine, photos); await b.get(pages[0], 'screenshot', scripts); for (const p of pages) { const from = now(), ok = await b.get(p, 'screenshot', scripts).then(() => 1, () => 0); ((each[p.site] ??= {})[n] ??= []).push(ok ? now() - from : 30000); } await b.stop(); });
  if (!small) for (const [site, r] of Object.entries(each)) line(`  picture of ${site}`, r, 'ms');
  const mid = {}; for (const n of NAMES) mid[n] = Object.values(each).map(r => median(r[n])); for (const n of NAMES) save('Picture, median page', n, 'everything', 'ms', mid[n]); console.log('Picture, one page at a time, median page:'.padEnd(46) + NAMES.map(n => `${n} ${median(mid[n]).toFixed(1)} ms`).join('   '));
}

// No timing: what each page gives in both browsers, so that a page that didn't arrive can't look fast.
async function check(set, scripts) {
  const site = await serve(set), words = b => new Set(b.toString().replace(/<(script|style|noscript|svg)[\s\S]*?<\/\1>/gi, ' ').replace(/<[^>]*>/g, ' ').toLowerCase().match(/\p{L}{3,}/gu) ?? []);
  const got = {}; for (const n of NAMES) { const b = await MAKE[n](engine); got[n] = []; for (const p of site.pages) got[n].push(await b.get(p, 'html', scripts).catch(e => Buffer.from(e.message))); await b.stop(); }
  site.pages.forEach((p, i) => { const [a, c] = NAMES.map(n => words(got[n][i])), same = [...c].filter(w => a.has(w)).length;
    if (set !== 'small' || same < c.size * 0.95) console.log(`${p.site.padEnd(34)} scripts ${scripts ? 'on ' : 'off'} words: ours ${a.size}, Chrome ${c.size}, ${(100 * same / (c.size || 1)).toFixed(0)} % of Chrome's are in ours   KB: ${NAMES.map(n => (got[n][i].length / 1024).toFixed(0)).join(' / ')}`); });
  console.log(`${site.pages.length} pages checked`); site.stop();
}

if (what === 'check') { await check('small', true); await check('small', false); await check('real', false); await check('real', true); process.exit(0); }
if (what === 'record') { const c = await chrome(), pages = await Promise.all(SITES.map(s => record(c.b, s))); await c.stop(); writeFileSync(FILE, JSON.stringify(pages)); process.exit(0); }
if (!what.startsWith('small') && what !== 'start' && !existsSync(FILE)) throw new Error('run it with "record" first');
const site = await serve(small ? 'small' : what), scripts = !what.endsWith('-off'), repeat = small ? 4 : scripts ? 10 : 6; // with fewer, the slowest page alone decides pages a second
if (what === 'start') line('From start to picture, small page', await both(n => cold(n, engine, site.pages[0])), 'ms');
else for (const photos of [false, true]) { photosNow = photos ? 'on' : 'off'; console.log(`\n${what}, photos ${photos ? 'on' : 'off'}`); await speeds(site.pages, scripts, repeat, photos); await pictures(site.pages, scripts, photos); await memory(site.pages, scripts, repeat, photos); }
site.stop(); process.exit(0);
