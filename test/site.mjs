// What the engine's tests share: a web site of functions, a folder that goes away, and a page to ask.
import { createServer } from 'node:http'; import { mkdtempSync, rmSync } from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { sleep } from './cdp.mjs';

/** `pages`: by path, a text of HTML or `(request, answer) => …`. `asked` counts the requests of each path. */
export async function site(pages) {
  const asked = {};
  const server = createServer((q, s) => {
    const at = q.url.split('?')[0], page = pages[at]; asked[at] = (asked[at] ?? 0) + 1;
    if (typeof page === 'function') return page(q, s);
    s.writeHead(page === undefined ? 404 : 200, { 'content-type': 'text/html', 'cache-control': 'no-store' }); s.end(page ?? '');
  });
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  return { asked, base: `http://127.0.0.1:${server.address().port}`, stop: () => { server.closeAllConnections(); server.close(); } };
}

export const folder = name => mkdtempSync(path.join(os.tmpdir(), `artery-${name}-`));
export const drop = async dir => { for (let i = 0; i < 20; i++) { try { rmSync(dir, { recursive: true, force: true }); return; } catch { await sleep(100); } } };

/** PASS and FAIL lines, and the exit code they make. */
export function checks() {
  let fails = 0;
  const check = (what, ok, more = '') => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what} ${more}`); };
  return { check, end: () => { console.log(`${fails} failed`); process.exit(fails ? 1 : 0); } };
}

/** A tab at `url` with `js(expression)` and `until(expression)`. */
export async function visit(c, url) {
  const t = await c.open(); await t.send('Page.enable');
  t.js = async expression => (await t.send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result.value;
  t.until = async (expression, ms = 8000) => { for (const end = Date.now() + ms; Date.now() < end; await sleep(30)) if (await t.js(expression).catch(() => false)) return true; return false; };
  t.close = () => c.send('Target.closeTarget', { targetId: t.id });
  await t.send('Page.navigate', { url }); return t;
}
