// Times the recorded big pages in both real windows, scripts and photos on: from asking for a page until its load event, timed by the server of replay.mjs.
// usage: node test/windows.mjs [rounds]   (record the pages first: times.mjs record)
import { spawn, spawnSync } from 'node:child_process'; import { existsSync, readFileSync, writeFileSync } from 'node:fs'; import path from 'node:path';
import { connect, sleep, now } from './cdp.mjs'; import { FLAGS, temp, drop } from './browsers.mjs';

const HERE = import.meta.dirname, rounds = +(process.argv[2] ?? 3), LIMIT = 15000, CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const SITES = ['www.google.com', 'www.youtube.com', 'en.wikipedia.org/wiki/Main_Page', 'github.com', 'edition.cnn.com', 'telex.hu'];
const site = spawn(process.execPath, [path.join(HERE, 'replay.mjs'), path.join(HERE, '../.work/pages.json'), 'timed'], { stdio: ['ignore', 'pipe', 'inherit'] });
let s = ''; for await (const d of site.stdout) { s += d; if (s.endsWith('\n')) break; }
const pages = JSON.parse(s).filter(p => SITES.includes(p.site)), got = new Map(pages.map(p => [p.url, { site: p.site, ours: [], chrome: [] }]));

function ours() {
  const r = spawnSync('powershell.exe', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(HERE, 'windows.ps1'), '-Urls', pages.map(p => p.url).join(','), '-Rounds', `${rounds}`], { encoding: 'utf8' });
  if (r.stderr) console.log(r.stderr.slice(0, 600));
  for (const l of r.stdout.trim().split(/\r?\n/)) { const [url, ms] = l.split(' '); got.get(url)?.ours.push(ms === 'timeout' ? LIMIT : +ms); }
}

// An ordinary Chrome window: with its graphics card, and a new tab for each page, as ours.
async function chrome() {
  const dir = temp(), flags = FLAGS.filter(f => !['--headless=new', '--disable-gpu', '--hide-scrollbars'].includes(f)).concat('--window-size=1200,900');
  spawn(CHROME, [...flags, '--remote-debugging-port=0', `--user-data-dir=${dir}`, 'about:blank'], { stdio: 'ignore' });
  const f = path.join(dir, 'DevToolsActivePort'); for (let i = 0; i < 200 && !existsSync(f); i++) await sleep(50);
  await sleep(2000); const [port, at] = readFileSync(f, 'utf8').split('\n'), b = await connect(`ws://127.0.0.1:${port}${at.trim()}`);
  const server = new URL(pages[0].url).origin, times = async () => (await fetch(`${server}/__times`)).json();
  for (let r = 0; r < rounds; r++) for (const p of pages) {
    await fetch(`${server}/__forget`); const n = (await times()).length, t = await b.open(); await sleep(600); const from = now(); await t.send('Page.navigate', { url: p.url });
    let all = []; while (all.length <= n && now() - from < LIMIT) { await sleep(100); all = await times(); }
    got.get(p.url).chrome.push(all[n] ?? LIMIT); await b.send('Target.closeTarget', { targetId: t.id }); await sleep(700);
  }
  await b.send('Browser.close').catch(() => {}); await sleep(1000); drop(dir);
}

ours(); for (const g of got.values()) console.log(g.site, 'Artery', g.ours.map(Math.round).join(' '), '(15000: not loaded by then)'); await chrome(); writeFileSync(path.join(HERE, '../.work/windows.json'), JSON.stringify([...got.values()])); const median = a => [...a].sort((x, y) => x - y)[a.length >> 1], show = a => `${(median(a) / 1000).toFixed(2)} s (${a.map(x => (x / 1000).toFixed(2)).join(', ')})`;
for (const g of got.values()) console.log(g.site.padEnd(32), 'Artery', show(g.ours).padEnd(32), 'Chrome', show(g.chrome)); site.kill(); process.exit(0);
