// Checks downloads: 300 MB in pieces, whole and with flat memory, over HTTP/1.1 and HTTP/2, and that one that is
// cancelled, cut off or not allowed leaves nothing. usage: node test/download_big.mjs engine.exe   (about half a minute)
import { createHash } from 'node:crypto'; import { createReadStream, existsSync, readdirSync, readFileSync, statSync } from 'node:fs'; import { execFileSync } from 'node:child_process';
import { createSecureServer } from 'node:http2'; import { gzipSync } from 'node:zlib'; import path from 'node:path';
import { start, sleep, now } from './cdp.mjs'; import { site, folder, drop, checks, visit } from './site.mjs';

const exe = process.argv[2] ?? 'dist/engine/blood-browser.exe', { check, end } = checks(), dir = folder('download'), MB = 1 << 20, BIG = 300 * MB;
const piece = Buffer.alloc(MB); for (let i = 0; i < MB; i++) piece[i] = (i * 31 + (i >> 8)) & 255;
const numbered = n => { const b = Buffer.from(piece); b.writeUInt32LE(n); return b; };
const digest = of => { const h = createHash('sha256'); for (let n = 0; n < of / MB; n++) h.update(numbered(n)); return h.digest('hex'); };
const digestOf = file => new Promise((ok, no) => { const h = createHash('sha256'); createReadStream(file).on('data', d => h.update(d)).on('end', () => ok(h.digest('hex'))).on('error', no); });

/** Sends `size` bytes as fast as they are taken, or `each` ms apart, and counts them in `gone`. */
const gone = {}; let closed = 0;
const send = (name, size, { told = size, each = 0 } = {}) => async (q, s) => {
  let open = true, go = () => {}; s.on('drain', () => go()); s.on('close', () => { if (open) closed++; open = false; go(); }); s.on('error', () => {}); gone[name] = 0;
  s.writeHead(200, { 'content-type': 'application/octet-stream', 'content-length': told, 'content-disposition': `attachment; filename="${name}"` });
  for (let n = 0; n < size / MB && open; n++) { if (!s.write(numbered(n))) await new Promise(r => { go = r; }); gone[name] += MB; if (each) await sleep(each); }
  open = false; if (told === size) s.end(); else s.destroy();
};
const zeros = gzipSync(Buffer.alloc(100 * MB));
const pages = {
  '/': '<!doctype html><title>D</title><a id=text download="my page.html" href=/text>x</a><a id=blob download=blob.bin>y</a>', '/text': '<p>not shown</p>',
  '/big': send('big.bin', BIG), '/slow': send('slow.bin', BIG, { each: 20 }), '/cut': send('cut.bin', 20 * MB, { told: 50 * MB }),
  '/packed': (q, s) => { s.writeHead(200, { 'content-type': 'application/zip', 'content-encoding': 'gzip', 'content-disposition': 'attachment; filename=packed.zip' }); s.end(zeros); },
};
const s = await site(pages), key = n => readFileSync(path.join(import.meta.dirname, 'tls', n));
const two = createSecureServer({ key: key('good.key'), cert: key('good.pem') }, (q, a) => (pages[q.url] ?? pages['/big'])(q, a)); await new Promise(r => two.listen(0, '127.0.0.1', r));

/** The most memory a process had so far, in MB. */
const peak = pid => process.platform === 'win32'
  ? Number(execFileSync('powershell', ['-NoProfile', '-Command', `(Get-Process -Id ${pid}).PeakWorkingSet64`]).toString()) / MB
  : Number(/VmHWM:\s+(\d+)/.exec(readFileSync(`/proc/${pid}/status`, 'latin1'))[1]) / 1024;
const c = await start(exe, { BLOOD_BROWSER_CLIENT_FILES: '1' }, true), seen = new Map();
c.on.push(m => {
  const p = m.params; if (m.method === 'Browser.downloadWillBegin') seen.set(p.guid, { guid: p.guid, name: p.suggestedFilename, steps: [] });
  if (m.method === 'Browser.downloadProgress') { const d = seen.get(p.guid); d.steps.push(p.receivedBytes); d.total = p.totalBytes; if (p.state !== 'inProgress') { d.state = p.state; d.file = p.filePath; } }
});
const last = name => [...seen.values()].filter(d => d.name === name).pop();
const until = async (ok, ms = 60000) => { for (const stop = now() + ms; now() < stop; await sleep(20)) if (ok()) return true; return false; };
const over = name => until(() => last(name)?.state), left = () => readdirSync(dir).join(' ');
const go = (t, url) => t.send('Page.navigate', { url }).catch(() => {});

async function large(t, url, what) {
  const page = (await c.send('Blood.processes')).pages.find(p => p.targetId === t.id), before = [peak(page.pid), peak(c.e.pid)], from = now();
  const count = seen.size; go(t, url); await until(() => seen.size > count); const d = last('big.bin'); let part = false;
  await until(() => { part ||= existsSync(path.join(dir, 'big.bin.part')); return d.state; });
  check(`${what}: 300 MB come whole`, d.state === 'completed' && statSync(d.file).size === BIG && await digestOf(d.file) === digest(BIG), `${((now() - from) / 1000).toFixed(1)} s with the check`);
  check(`${what}: in big.bin.part until then`, part && !existsSync(path.join(dir, 'big.bin.part')));
  check(`${what}: progress goes up to the whole`, d.steps.length > 2 && d.steps.every((n, i) => !i || n >= d.steps[i - 1]) && d.steps.at(-1) === BIG && d.total === BIG, `${d.steps.length} events`);
  const more = [peak(page.pid) - before[0], peak(c.e.pid) - before[1]];
  check(`${what}: memory stays flat`, more[0] < 90 && more[1] < 40, `page +${more[0].toFixed(0)} MB, front +${more[1].toFixed(0)} MB`);
}

async function small(t) {
  await go(t, `${s.base}/packed`); await over('packed.zip'); const d = last('packed.zip');
  check('a packed file of 100 MB is unpacked', d?.state === 'completed' && statSync(d.file).size === 100 * MB);
  await t.js(`text.click()`); await over('my page.html'); check('a link saves a page under its name', readFileSync(last('my page.html').file, 'utf8') === pages['/text']);
  await t.js(`(()=>{const b=new Uint8Array(${20 * MB}); b.fill(9); blob.href=URL.createObjectURL(new Blob([b])); blob.click()})()`); await over('blob.bin');
  const b = last('blob.bin'); check('a blob of 20 MB is saved', b?.state === 'completed' && readFileSync(b.file).every(x => x === 9) && statSync(b.file).size === 20 * MB);
}

async function stopped(t) {
  const have = left(); await go(t, `${s.base}/cut`); await over('cut.bin');
  check('one that is cut off is canceled, and its part deleted', last('cut.bin')?.state === 'canceled' && left() === have, left());
  go(t, `${s.base}/slow`); await until(() => last('slow.bin')?.steps.at(-1) > 5 * MB); const d = last('slow.bin'), was = closed;
  check('a slow one grows on the disk', existsSync(path.join(dir, 'slow.bin.part')) && !d.state);
  await c.send('Browser.cancelDownload', { guid: d.guid }); await over('slow.bin');
  check('a cancelled one is deleted, and the server hears of it', d.state === 'canceled' && left() === have && await until(() => closed > was, 5000), left());
  const u = await visit(c, `${s.base}/`), count = seen.size; await u.until(`document.title==='D'`); go(u, `${s.base}/slow`);
  await until(() => seen.size > count && last('slow.bin').steps.at(-1) > 2 * MB); await u.close(); await over('slow.bin');
  check('closing the tab ends its downloads', last('slow.bin').state === 'canceled' && left() === have, left());
  await c.send('Browser.setDownloadBehavior', { behavior: 'deny', eventsEnabled: true }); go(t, `${s.base}/big`);
  const known = seen.size; await until(() => seen.size > known); await over('big.bin'); await sleep(300);
  check('one that is not allowed is canceled at once', last('big.bin').state === 'canceled' && left() === have && gone['big.bin'] < 100 * MB, `${gone['big.bin'] / MB} MB came`);
}

try {
  await c.send('Browser.setDownloadBehavior', { behavior: 'allow', downloadPath: dir, eventsEnabled: true });
  const t = await visit(c, `${s.base}/`); await t.until(`document.title==='D'`);
  await large(t, `${s.base}/big`, 'HTTP/1.1');
  await t.send('Security.setIgnoreCertificateErrors', { ignore: true }); await large(t, `https://127.0.0.1:${two.address().port}/big`, 'HTTP/2');
  check('the second has a name of its own', left().includes('big (1).bin'));
  check('the page is still there', await t.js('document.title') === 'D');
  await small(t); await stopped(t);
} catch (e) { check('the test runs to its end', false, e.stack); } finally { c.stop(); }
two.close(); s.stop(); await new Promise(r => setTimeout(r, 300)); await drop(dir); end();
