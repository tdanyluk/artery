import { spawn } from 'node:child_process'; import path from 'node:path';
export const sleep = ms => new Promise(r => setTimeout(r, ms)), now = () => performance.now();
export async function start(exe, env = {}) {
  const port = 20000 + Math.floor(Math.random() * 20000), tok = 'x'.repeat(32);
  const e = spawn(path.resolve(exe), ['serve', '--cdp', '--port', `${port}`, '--allow-private-networks'], { env: { ...process.env, BLOOD_BROWSER_TOKEN: tok, ...env }, stdio: ['ignore', 'inherit', 'inherit'] });
  let ws; for (let i = 0; !ws && i < 80; i++) ws = await new Promise(r => { const w = new WebSocket(`ws://127.0.0.1:${port}/?token=${tok}`); w.onopen = () => r(w); w.onerror = () => setTimeout(() => r(null), 100); });
  let id = 0; const wait = new Map(), on = [];
  const send = (method, params = {}, to = '') => new Promise((ok, no) => { wait.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, ...(to ? { sessionId: to } : {}) })); });
  ws.onmessage = m => { m = JSON.parse(m.data); if (m.id) { const w = wait.get(m.id); wait.delete(m.id); m.error ? w.no(new Error(m.error.message)) : w.ok(m.result); } else for (const f of on) f(m); };
  const open = async (url = 'about:blank') => { const { targetId } = await send('Target.createTarget', { url }); const s = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId; return { targetId, s, send: (m, p) => send(m, p, s) }; };
  return { e, ws, send, on, open, stop: () => e.kill() };
}
