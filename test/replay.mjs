// Serves recorded pages from this computer: https://host/path becomes http://127.0.0.1:port/host/path, also inside the files.
import { createServer } from 'node:http'; import { readFileSync } from 'node:fs'; import { pathToFileURL } from 'node:url';
const TEXT = /html|css|javascript|json|xml|svg/;

function rewrite(text, hosts, base) {
  return text.replace(/(?:https?:)?(\\?\/)(\\?\/)([a-z0-9][a-z0-9.-]*\.[a-z]{2,})(?=[/\\"'?)\s])/gi, (all, a, b, host) => hosts.has(host.toLowerCase()) ? `${base}/${host.toLowerCase()}`.replaceAll('/', a) : all)
    .replace(/ integrity=/gi, ' data-was=').replace(/http-equiv=(["']?)Content-Security-Policy/gi, 'data-was=$1csp');
}

// Tells this server when the page has loaded, so that every browser is timed by the same clock.
const TELL = `<script>if (top === self) addEventListener('load', () => fetch('/__loaded', { method: 'POST' }))</script>`;

// With `timed`, /__times lists how long each opened page took, from asking for it until its load event, in ms.
export async function replay(recorded, timed = false) {
  const files = new Map(), hosts = new Set(), mains = new Set(), times = []; let missing = 0, asked = 0;
  for (const p of recorded) for (const url of Object.keys(p.files)) hosts.add(new URL(url).host);
  const site = createServer((q, r) => {
    if (q.url === '/__loaded') { if (asked) times.push(performance.now() - asked); asked = 0; return r.writeHead(204).end(); }
    if (q.url === '/__times') { r.writeHead(200, { 'Content-Type': 'application/json' }); return r.end(JSON.stringify(times)); }
    if (mains.has(q.url) && !asked) asked = performance.now();
    if (q.url === '/__forget') { asked = 0; return r.writeHead(204).end(); }
    // A path without a host belongs to the page that asked for it.
    const from = /^http:\/\/127[^/]*\/([^/]+)\//.exec(q.headers.referer ?? '')?.[1], bare = q.url.split('?')[0];
    const f = files.get(q.url) ?? files.get(bare) ?? files.get(`/${from}${q.url}`) ?? files.get(`/${from}${bare}`);
    if (!f) { missing++; r.writeHead(404, { 'Cache-Control': 'no-store' }); return r.end(); }
    r.writeHead(200, { 'Content-Type': f.type, 'Cache-Control': 'no-store', 'Access-Control-Allow-Origin': '*' }); r.end(f.body);
  }).listen(0, '127.0.0.1');
  await new Promise(ok => site.once('listening', ok));
  const base = `http://127.0.0.1:${site.address().port}`, local = url => { const u = new URL(url); return `/${u.host}${u.pathname}${u.search}`; };
  for (const p of recorded) for (const [url, f] of Object.entries(p.files)) {
    const raw = Buffer.from(f.body, 'base64'), type = f.type || 'application/octet-stream', body = TEXT.test(type) ? Buffer.from(rewrite(raw.toString('utf8'), hosts, base)) : raw, at = local(url);
    files.set(at, { type, body }); if (!files.has(at.split('?')[0])) files.set(at.split('?')[0], { type, body });
  }
  if (timed) for (const p of recorded) { const at = local(p.main), f = files.get(at); mains.add(at); f.body = Buffer.from(f.body.toString('utf8').replace(/<head[^>]*>/i, m => m + TELL)); }
  return { pages: recorded.map(p => ({ site: p.site, url: base + local(p.main), width: 1200, height: 800 })), missing: () => missing, close: () => site.close() };
}

// Blood Browser's own small test pages: its "small" page first, then the ones its benchmark names. Its framework apps need downloads, so they are left out.
async function ownPages() {
  const { corpus } = await import('../engine/tests/corpus/corpus.mjs'), { ids } = await import('../engine/bench/pages.mjs'), { serve } = await import('../engine/tests/lab/server.mjs');
  const text = readFileSync(new URL('../engine/bench/fixed/small.html', import.meta.url)), all = new Map(corpus().map(p => [p.id, p]));
  const s = await serve({ mounts: [(q, r, u) => u.pathname === '/small' && (r.writeHead(200, { 'content-type': 'text/html' }), r.end(text), true)] });
  return [{ site: 'small', url: s.origin + '/small', width: 800, height: 600 }, ...ids.filter(i => all.has(i)).map(i => { const p = all.get(i); return { site: i, url: s.url(p), width: p.width, height: p.height }; })];
}

// Started by itself it writes the list of pages in one line and serves them until it is stopped.
if (import.meta.url === pathToFileURL(process.argv[1]).href) {
  const pages = process.argv[2] === 'small' ? await ownPages() : (await replay(JSON.parse(readFileSync(process.argv[2])), process.argv[3] === 'timed')).pages;
  process.stdout.write(JSON.stringify(pages) + '\n');
}
