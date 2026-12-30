// The two browsers of times.mjs, each asked the way Blood Browser's own benchmark asks it.
import { spawn } from 'node:child_process'; import { mkdtempSync, readFileSync, existsSync, rmSync } from 'node:fs';
import os from 'node:os'; import path from 'node:path';
import { connect, sleep } from './cdp.mjs';

const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
export const FLAGS = ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--disable-background-networking', '--disable-component-update', '--disable-default-apps',
  '--disable-extensions', '--disable-sync', '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows', '--disable-breakpad',
  '--disable-search-engine-choice-screen', '--disable-features=Translate,OptimizationHints,MediaRouter,AutofillServerCommunication,PaintHolding', '--metrics-recording-only', '--no-pings', '--mute-audio',
  '--hide-scrollbars', '--lang=en-US', '--force-device-scale-factor=1', '--no-proxy-server'];
export const temp = () => mkdtempSync(path.join(os.tmpdir(), 'artery-times-'));
export const drop = dir => { try { rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }); } catch {} };

// Our engine as a page service: one request, one page.
export async function ours(exe, photos = true) {
  const port = 20000 + Math.floor(Math.random() * 20000), at = `http://127.0.0.1:${port}`;
  const e = spawn(path.resolve(exe), ['serve', '--port', `${port}`, '--workers', '8', '--allow-private-networks'], { stdio: 'ignore' });
  for (let i = 0; i < 160 && !(await fetch(at).catch(() => null)); i++) await sleep(50);
  const get = async (p, what, scripts) => {
    const r = await fetch(`${at}/v1/${what}`, { method: 'POST', headers: { 'content-type': 'application/json' }, signal: AbortSignal.timeout(30000),
      body: JSON.stringify({ url: p.url, width: p.width, height: p.height, scale: 1, wait_until: 'load', javascript: scripts, images: photos }) });
    if (!r.ok) throw new Error(`${what} ${r.status} ${(await r.text()).slice(0, 200)}`);
    return Buffer.from(await r.arrayBuffer());
  };
  return { pid: e.pid, get, stop: async () => { e.kill(); await sleep(300); } };
}

// Chrome over DevTools: a new page each time. It has no Markdown, so it hands over its HTML instead.
export async function chrome(exe, photos = true) {
  const dir = temp(), e = spawn(CHROME, [...FLAGS, ...(photos ? [] : ['--blink-settings=imagesEnabled=false']), '--remote-debugging-port=0', `--user-data-dir=${dir}`, 'about:blank'], { stdio: 'ignore' });
  const f = path.join(dir, 'DevToolsActivePort'); for (let i = 0; i < 200 && !existsSync(f); i++) await sleep(50);
  await sleep(150); const [port, at] = readFileSync(f, 'utf8').split('\n'), b = await connect(`ws://127.0.0.1:${port}${at.trim()}`);
  const get = async (p, what, scripts) => {
    const t = await b.open(); let hook; const loaded = new Promise(ok => { hook = m => { if (m.sessionId === t.session && m.method === 'Page.loadEventFired') ok(); }; b.on.push(hook); });
    try {
      await Promise.all([t.send('Page.enable'), t.send('Emulation.setDeviceMetricsOverride', { width: p.width, height: p.height, deviceScaleFactor: 1, mobile: false }), scripts || t.send('Emulation.setScriptExecutionDisabled', { value: true })]);
      await t.send('Page.navigate', { url: p.url });
      await Promise.race([loaded, sleep(30000).then(() => { throw new Error('no load event'); })]);
      if (what === 'screenshot') return Buffer.from((await t.send('Page.captureScreenshot', { format: 'png', captureBeyondViewport: false, optimizeForSpeed: true })).data, 'base64');
      const { root } = await t.send('DOM.getDocument', { depth: 0 });
      return Buffer.from((await t.send('DOM.getOuterHTML', { nodeId: root.nodeId })).outerHTML);
    } finally { b.on.splice(b.on.indexOf(hook), 1); await b.send('Target.closeTarget', { targetId: t.id }).catch(() => {}); }
  };
  return { pid: e.pid, b, get, stop: async () => { await b.send('Browser.close').catch(() => {}); await sleep(700); drop(dir); } };
}

// From starting the program until its picture of the page is complete.
export async function cold(name, exe, p) {
  const dir = temp(), out = path.join(dir, 'shot.png'), size = `${p.width},${p.height}`;
  const args = name === 'ours' ? ['screenshot', '--width', `${p.width}`, '--height', `${p.height}`, '--scale', '1', '-o', out, p.url] : [...FLAGS, '--incognito', `--user-data-dir=${dir}\\p`, `--window-size=${size}`, `--screenshot=${out}`, p.url];
  const whole = () => { try { return readFileSync(out).subarray(-8, -4).toString('latin1') === 'IEND'; } catch { return false; } };
  const from = performance.now(), e = spawn(name === 'ours' ? path.resolve(exe) : CHROME, args, { stdio: 'ignore' }), ended = new Promise(ok => e.once('exit', ok));
  while (!whole()) { if (performance.now() - from > 20000 || e.exitCode > 0) throw new Error(`${name}: no picture`); await sleep(1); }
  const ms = performance.now() - from; await ended; await sleep(name === 'ours' ? 30 : 400); drop(dir); return ms;
}
