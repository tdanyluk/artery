// Checks who encrypts: AWS-LC (the default) and the built-in code must both open pages over TLS 1.2 and 1.3,
// refuse wrong certificates, and be the code that was chosen. Everything runs on this PC.
// usage: node test/tls.mjs path/to/blood-browser.exe   (Node 22 or later; certificates: test/tls/make.sh)
import { spawn } from 'node:child_process';
import { flags as always } from './cdp.mjs';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { createServer } from 'node:https';
import net from 'node:net';
import path from 'node:path';

const exe = path.resolve(process.argv[2]), file = n => path.join(import.meta.dirname, 'tls', n);
const sleep = ms => new Promise(r => setTimeout(r, ms));
const within = (p, ms, what) => { let t; return Promise.race([p, new Promise((_, no) => { t = setTimeout(() => no(new Error(`${what}: nothing in ${ms} ms`)), ms); })]).finally(() => clearTimeout(t)); };
const listen = s => new Promise(r => s.listen(0, '127.0.0.1', () => r(s.address().port)));
let failed = 0;
const check = (what, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what}${more ? `: ${more}` : ''}`); };

/** The cipher suites a ClientHello offers. */
const suites = b => {
  if (b[0] !== 22 || b[5] !== 1) return [];
  const at = 44 + b[43], n = b.readUInt16BE(at);
  return Array.from({ length: n / 2 }, (_, i) => b.readUInt16BE(at + 2 + i * 2));
};
const RSA_SUITES = [0x9c, 0x9d]; // TLS 1.2 without forward secrecy: only the built-in code offers it.

/** An HTTPS server for one version and certificate. `hellos` holds what each connection offered. */
const server = async (version, cert) => {
  const https = createServer({ key: readFileSync(file(`${cert}.key`)), cert: readFileSync(file(`${cert}.pem`)), minVersion: version, maxVersion: version }, (q, s) => {
    s.setHeader('content-type', 'text/html'); s.end(`<!doctype html><title>${q.socket.getProtocol()}</title>${'x'.repeat(300000)}<i id=end></i>`);
  });
  https.on('tlsClientError', () => {});
  const behind = await listen(https), hellos = [];
  const front = net.createServer(c => {
    const to = net.connect(behind, '127.0.0.1');
    c.once('data', d => hellos.push(suites(d)));
    c.pipe(to); to.pipe(c); c.on('error', () => to.destroy()); to.on('error', () => c.destroy());
  });
  return { port: await listen(front), hellos, close: () => { front.close(); https.close(); https.closeAllConnections(); } };
};
const sites = {
  'TLS 1.2': await server('TLSv1.2', 'good'), 'TLS 1.3': await server('TLSv1.3', 'good'),
  'wrong name': await server('TLSv1.3', 'name'), 'wrong name, TLS 1.2': await server('TLSv1.2', 'name'),
  'unknown authority': await server('TLSv1.3', 'unknown'), 'unknown authority, TLS 1.2': await server('TLSv1.2', 'unknown'),
};

/** Start the engine. `env` and `flags` make the choice. */
const start = async (env, flags) => {
  const token = randomBytes(16).toString('hex'), clean = { ...process.env, BLOOD_BROWSER_TOKEN: token, BLOOD_BROWSER_CA_FILE: file('ca.pem') };
  delete clean.BLOOD_BROWSER_TLS;
  const child = spawn(exe, ['serve', '--cdp', '--port', '0', '--allow-private-networks', ...always, ...flags], { env: { ...clean, ...env }, stdio: ['ignore', 'ignore', 'pipe'] });
  try {
    let said = ''; child.stderr.setEncoding('utf8').on('data', d => { said += d; });
    const address = () => said.match(/DevTools listening on ws:\/\/[^:]+:(\d+)/)?.[1];
    for (let i = 0; !address() && i < 400; i++) await sleep(50);
    if (!address()) throw new Error(`the engine did not start: ${said}`);
    return { ...await talk(`ws://127.0.0.1:${address()}/?token=${token}`), said: () => said, stop: () => child.kill() };
  } catch (e) { child.kill(); throw e; }
};
/** DevTools at `url`. */
const talk = async url => {
  const ws = new WebSocket(url), waiting = new Map(), events = []; let id = 0;
  await within(new Promise((ok, no) => { ws.onopen = ok; ws.onerror = () => no(new Error('no connection')); }), 5000, 'connect');
  ws.onmessage = e => { const m = JSON.parse(e.data); if (!m.id) { events.push(m); return; } const w = waiting.get(m.id); waiting.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); };
  const send = (method, params = {}, sessionId) => within(new Promise((ok, no) => { waiting.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, sessionId })); }), 30000, method);
  return { send, events };
};

/** Open `site` in a new tab: its title, or why it didn't open, and the suites that were offered. */
const visit = async (engine, site) => {
  const { targetId } = await engine.send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await engine.send('Target.attachToTarget', { targetId, flatten: true });
  await engine.send('Page.enable', {}, sessionId); await engine.send('Network.enable', {}, sessionId);
  site.hellos.length = 0; engine.events.length = 0;
  const { errorText = '' } = await engine.send('Page.navigate', { url: `https://localhost:${site.port}/` }, sessionId);
  let title = '';
  for (let i = 0; !errorText && !title && i < 100; i++) {
    title = (await engine.send('Runtime.evaluate', { expression: "document.getElementById('end') ? document.title : ''", returnByValue: true }, sessionId)).result.value;
    if (!title) await sleep(50);
  }
  const lost = engine.events.find(m => m.method === 'Network.loadingFailed')?.params;
  await engine.send('Target.closeTarget', { targetId });
  return { title, error: errorText, detail: lost?.detail ?? '', offered: site.hellos.flat(), asked: site.hellos.length };
};
/** Whether the code that was chosen sent the ClientHello. */
const took = (choice, r) => r.offered.length > 0 && RSA_SUITES.some(s => r.offered.includes(s)) === (choice === 'builtin');

const run = async (what, choice, env, flags, names) => {
  const engine = await start(env, flags);
  try {
    await sleep(200);
    check(`${what}: the engine says so`, engine.said().includes(`TLS: ${choice}`), engine.said().match(/TLS: .*/)?.[0]);
    for (const name of names) {
      const r = await visit(engine, sites[name]), good = name.startsWith('TLS'), why = `${r.title || r.error} ${r.detail}`.trim();
      if (choice === 'nonsense') { check(`${what}: ${name} fails before anything is sent`, r.error !== '' && r.offered.length === 0, why); continue; }
      check(`${what}: ${name} ${good ? 'opens' : 'is refused'}`, good ? r.title === `TLSv${name.slice(4)}` : /ERR_CERT/.test(r.error), why);
      check(`${what}: ${name} used ${choice}`, took(choice, r), `${r.offered.length} suites offered`);
    }
  } finally { engine.stop(); }
};
const all = Object.keys(sites), one = ['TLS 1.3'];
const test = (...a) => run(...a).catch(e => check(a[0], false, e.message));
if (process.platform === 'win32') await test('nothing set', 'aws-lc', {}, [], all);
else await test('aws-lc', 'aws-lc', { BLOOD_BROWSER_TLS: 'aws-lc' }, [], all);
await test('variable builtin', 'builtin', { BLOOD_BROWSER_TLS: 'builtin' }, [], all);
await test('flag aws-lc over the variable', 'aws-lc', { BLOOD_BROWSER_TLS: 'builtin' }, ['--tls=aws-lc'], one);
await test('flag builtin over the variable', 'builtin', { BLOOD_BROWSER_TLS: 'aws-lc' }, ['--tls=builtin'], one);
await test('unknown name', 'nonsense', { BLOOD_BROWSER_TLS: 'nonsense' }, [], one);
for (const s of Object.values(sites)) s.close();
console.log(`${failed} failed`);
process.exit(failed ? 1 : 0);
