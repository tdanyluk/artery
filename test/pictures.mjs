// What a picture of a page costs packed as JPEG over the connection, and through shared memory as the window uses it.
// usage: node test/pictures.mjs path/to/blood-browser.exe [address ...]   (Node 22 or later, about 20 s per page)
import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const sleep = ms => new Promise(r => setTimeout(r, ms)), now = () => performance.now();
const pages = process.argv.slice(3); if (!pages.length) pages.push('https://en.wikipedia.org/wiki/Budapest', 'https://telex.hu/');
const token = randomBytes(16).toString('hex'), dir = mkdtempSync(path.join(os.tmpdir(), 'pictures-'));
const engine = spawn(path.resolve(process.argv[2]), ['serve', '--cdp', '--port', '0', '--user-data-dir', dir], { env: { ...process.env, BLOOD_BROWSER_TOKEN: token }, stdio: 'ignore' });
const middle = list => list.sort((a, b) => a - b)[list.length >> 1] ?? NaN;
try {
  let port; for (let i = 0; !port && i < 100; i++) { await sleep(100); try { port = readFileSync(path.join(dir, 'DevToolsActivePort'), 'utf8').split('\n')[0]; } catch {} }
  const ws = new WebSocket(`ws://127.0.0.1:${port}/?token=${token}`); await new Promise((ok, no) => { ws.onopen = ok; ws.onerror = no; });
  let id = 0, session, bytes = 0; const waiting = new Map();
  const send = (method, params = {}, to = session) => new Promise((ok, no) => { waiting.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, ...(to ? { sessionId: to } : {}) })); });
  ws.onmessage = e => { const m = JSON.parse(e.data); if (!m.id) return; bytes = e.data.length; const w = waiting.get(m.id); waiting.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); };
  for (const url of pages) {
    session = ''; const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
    session = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId;
    await send('Page.enable'); await send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 688, deviceScaleFactor: 1.5, mobile: false });
    await send('Page.navigate', { url }); await sleep(8000);
    const shot = { clip: { x: 0, y: 688, width: 1200, height: 1440, scale: 1 }, withoutStill: true }, ways = { jpeg: { format: 'jpeg', quality: 90 }, shared: { shared: true } };
    for (const [way, how] of Object.entries(ways)) {
      const took = []; let sent = 0;
      for (let i = 0; i < 9; i++) { const from = now(), r = await send('Page.captureScreenshot', { ...shot, ...how }); took.push(now() - from); sent = bytes; if (r.shared) await send('Page.releasePicture', { name: r.shared.name }); else if (!r.data) throw new Error('no picture'); }
      console.log(`${url} ${way}: ${middle(took).toFixed(0)} ms for two screens, ${(sent / 1024).toFixed(0)} KB over the connection`);
    }
    await send('Target.closeTarget', { targetId }, '');
  }
  ws.close();
} finally { engine.kill(); await sleep(300); rmSync(dir, { recursive: true, force: true }); }
process.exit(0);
