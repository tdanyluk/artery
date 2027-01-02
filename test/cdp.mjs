import { spawn } from 'node:child_process'; import path from 'node:path';
export const sleep = ms => new Promise(r => setTimeout(r, ms)), now = () => performance.now();
// NETWORK_PROCESS=1 runs a test with the engine's network in a process of its own.
export const flags = process.env.NETWORK_PROCESS ? ['--network-process'] : [];
const socket = url => new Promise(r => { const w = new WebSocket(url); w.onopen = () => r(w); w.onerror = () => r(); });

// Talks to a browser's DevTools at `url`, and waits up to 8 s for it to start.
export async function connect(url) {
  let ws; for (let i = 0; !ws && i < 160; i++) { ws = await socket(url); if (!ws) await sleep(50); }
  if (!ws) throw new Error(`nothing answers at ${url.split('?')[0]}`);
  let id = 0; const wait = new Map(), on = [];
  const send = (method, params = {}, to = '') => new Promise((ok, no) => { wait.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, ...(to ? { sessionId: to } : {}) })); });
  ws.onmessage = m => { m = JSON.parse(m.data); if (m.id) { const w = wait.get(m.id); wait.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); } else for (const f of on) f(m); };
  const open = async (at = 'about:blank') => {
    const { targetId } = await send('Target.createTarget', { url: at });
    const s = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId;
    return { id: targetId, session: s, send: (m, p) => send(m, p, s) };
  };
  return { ws, send, on, open };
}

export async function start(exe, env = {}, quiet = false, more = []) {
  const port = 20000 + Math.floor(Math.random() * 20000), tok = 'x'.repeat(32), out = quiet ? 'ignore' : 'inherit';
  const e = spawn(path.resolve(exe), ['serve', '--cdp', '--port', `${port}`, '--allow-private-networks', ...flags, ...more], { env: { ...process.env, BLOOD_BROWSER_TOKEN: tok, ...env }, stdio: ['ignore', out, out] });
  return { e, ...await connect(`ws://127.0.0.1:${port}/?token=${tok}`), stop: () => e.kill() };
}
