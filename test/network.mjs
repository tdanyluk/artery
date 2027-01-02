// The engine's network in a process of its own (--network-process): pages load through it, nobody else gets a page's link,
// and when it dies its pages end and new ones work. Windows only.   usage: node test/network.mjs path/to/blood-browser.exe
import { execFileSync } from 'node:child_process'; import { createServer } from 'node:http'; import net from 'node:net';
process.env.NETWORK_PROCESS = '1';
const { start, sleep } = await import('./cdp.mjs');
const ask = command => execFileSync('powershell', ['-NoProfile', '-Command', command], { encoding: 'utf8' }).split(/\r?\n/).map(x => x.trim()).filter(Boolean);
let failed = 0; const check = (what, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what} ${more}`); };

const from = [];
const site = createServer((q, s) => { from.push(q.socket.remotePort); s.setHeader('content-type', 'text/html'); s.end(`<title>${q.url}</title>`); });
await new Promise(r => site.listen(0, '127.0.0.1', r)); site.keepAliveTimeout = 60000;
const base = `http://127.0.0.1:${site.address().port}`, c = await start(process.argv[2], {}, true);

// Waits for `path` to be open in tab `p`.
const load = async (p, path) => {
  await p.send('Page.navigate', { url: base + path });
  for (let i = 0; i < 100; i++) { if ((await p.send('Runtime.evaluate', { expression: 'document.title' })).result.value === path) return true; await sleep(30); }
  return false;
};
const network = () => ask(`Get-CimInstance Win32_Process -Filter "ParentProcessId=${c.e.pid}" | Where-Object { $_.CommandLine -match '__net' } | ForEach-Object { $_.ProcessId }`).map(Number);
// How long a connection that says `bytes` stays open, in ms, and what it hears.
const stranger = (port, bytes) => new Promise(done => {
  const t = performance.now(); let heard = 0; const s = net.connect(port, '127.0.0.1', () => { if (bytes) s.write(bytes); });
  s.on('data', d => { heard += d.length; }).on('error', () => {}).on('close', () => done({ ms: performance.now() - t, heard }));
  setTimeout(() => s.destroy(), 12000);
});

try {
  const a = await c.open(), b = await c.open();
  check('two tabs load', await load(a, '/a') && await load(b, '/b'));
  const [pid, ...more] = network();
  check('there is one network process', pid > 0 && !more.length, `${pid}`);
  const owners = ask(`Get-NetTCPConnection -LocalPort ${from.join(',')} -RemotePort ${site.address().port} | ForEach-Object { $_.OwningProcess }`).map(Number);
  check('it made the connections', owners.length > 0 && owners.every(o => o === pid), owners.join(' '));
  const [port] = ask(`Get-NetTCPConnection -State Listen -OwningProcess ${pid} | ForEach-Object { "$($_.LocalAddress) $($_.LocalPort)" }`).map(x => x.split(' '));
  check('it listens on loopback only', port[0] === '127.0.0.1', port.join(':'));
  const tries = await Promise.all([stranger(port[1], ''), stranger(port[1], 'F'.repeat(32)), stranger(port[1], 'F'.repeat(40))]);
  check('strangers are sent away and hear nothing', tries.every(t => t.ms < 9000 && !t.heard), tries.map(t => Math.round(t.ms)).join(' '));
  check('pages go on', await load(a, '/again'));
  // Its tabs end when the network process dies. That has to come quickly, and not as a page that loads forever.
  const crashed = new Promise(r => { const ids = new Set(); c.on.push(m => { if (m.method === 'Target.targetCrashed') { ids.add(m.params.targetId); if (ids.has(a.id) && ids.has(b.id)) r(true); } }); setTimeout(r, 5000, false); });
  await c.send('Target.setDiscoverTargets', { discover: true });
  process.kill(pid);
  check('tabs say so when it dies', await crashed);
  check('a new tab works', await load(await c.open(), '/new') && network()[0] !== pid);
} catch (e) { check('no error', false, e.stack); }
c.stop(); site.close(); site.closeAllConnections();
process.exit(failed ? 1 : 0);
