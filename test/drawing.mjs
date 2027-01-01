// The thread that draws strips of a page: its strips are those of the page's own thread, and they come while a script runs.
// usage: node test/drawing.mjs path/to/blood-browser.exe   (Node 22 or later, and Python for the shared memory)
import { spawn } from 'node:child_process';
import { createServer } from 'node:http';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';
import { deflateSync, crc32 } from 'node:zlib';
import { start, sleep, now } from './cdp.mjs';

const part = (name, body) => { const b = Buffer.concat([Buffer.from(name), body]), n = Buffer.alloc(4), c = Buffer.alloc(4); n.writeUInt32BE(body.length); c.writeUInt32BE(crc32(b)); return Buffer.concat([n, b, c]); };
const png = (w, h) => {
  const rows = Buffer.alloc((w * 3 + 1) * h), head = Buffer.from([0, 0, 0, 0, 0, 0, 0, 0, 8, 2, 0, 0, 0]); head.writeUInt32BE(w); head.writeUInt32BE(h, 4);
  for (let y = 0; y < h; y++) for (let x = 0; x < w * 3; x++) rows[y * (w * 3 + 1) + 1 + x] = (x * 5 + y * 3 + (x * y >> 6)) & 255;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), part('IHDR', head), part('IDAT', deflateSync(rows)), part('IEND', Buffer.alloc(0))]);
};
const block = i => `<section id=s${i}><h2>Part ${i}</h2><p>Some words to read, with <b>bold</b> ones and <a href=#>a link</a>, ${'and more '.repeat(30)}</p>
<img src=/pic.png?${i % 5} width=${200 + i % 5 * 31}><div class=g></div><div class=r>turned</div><div class=f>blurred</div><div class=t></div></section>`;
const page = `<!doctype html><title>Long</title><style>body{margin:0;font:16px Arial}section{height:560px;padding:10px;border-bottom:1px solid #999;position:relative}
section:nth-child(odd){background:#f4f6fa}header{position:sticky;top:0;height:50px;background:#fffc;backdrop-filter:blur(6px);z-index:2}
.g{width:300px;height:60px;border-radius:12px;background:linear-gradient(90deg,#f80,#08f);box-shadow:0 4px 12px #0006}.r{position:absolute;right:60px;top:60px;padding:20px;background:#cfc;transform:rotate(7deg)}
.f{position:absolute;right:60px;top:200px;padding:20px;background:#fcc;filter:blur(2px);opacity:.8}.t{height:40px;background:url(/pic.png?9) 0 0/30px 20px}</style>
<header>Stays</header>${Array.from({ length: 40 }, (_, i) => block(i)).join('')}<canvas id=c width=300 height=100></canvas><script>c.getContext('2d').fillRect(10,10,90,50)</script>`;
const site = createServer((q, s) => { const pic = q.url.startsWith('/pic'); s.setHeader('content-type', pic ? 'image/png' : 'text/html'); setTimeout(() => s.end(pic ? png(q.url.includes('big') ? 640 : 30, q.url.includes('big') ? 400 : 20) : page), q.url.includes('slow') ? 1200 : 0); });
await new Promise(r => site.listen(0, '127.0.0.1', r));

let failed = 0;
const check = (what, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what} ${more}`); };
const reader = spawn(process.platform === 'win32' ? 'python' : 'python3', [fileURLToPath(new URL('blocks.py', import.meta.url))], { stdio: ['pipe', 'pipe', 'inherit'] });
const waiting = []; createInterface(reader.stdout).on('line', l => waiting.shift()(l.split(' ').map(Number)));
const compare = (a, b) => new Promise(r => { waiting.push(r); reader.stdin.write(`${a.name} ${b.name} ${a.row * a.h}\n`); });

const b = await start(process.argv[2], {}, true);
try {
  const tab = await b.open(), send = tab.send, WIDTH = 1200, HIGH = 726;
  const back = p => p && send('Page.releasePicture', { name: p.name }).catch(() => {});
  let frames = 0;
  b.on.push(m => { if (m.method !== 'Page.screencastFrame') return; frames++; back(m.params.shared); send('Page.screencastFrameAck', { sessionId: m.params.sessionId }).catch(() => {}); });
  const js = async expression => (await send('Runtime.evaluate', { expression, returnByValue: true })).result.value;
  const ask = async (y, height, fromList = true, scale = 1) => {
    const from = now(), r = await send('Page.captureScreenshot', { shared: true, ...(fromList ? { fromList } : {}), withoutStill: true, clip: { x: 0, y, width: WIDTH, height, scale } });
    return { ...r, ms: now() - from };
  };
  // As the window does: while there is no tape of this place, or a newer one is on its way, ask again.
  const settled = async (y, height, after = 0, ms = 6000) => {
    for (const end = now() + ms; ; await sleep(50)) { const r = await ask(y, height); if (!r.incomplete && r.tape > after || now() > end) return r; back(r.shared); }
  };
  // Both threads' strips of one place: the same size, the same bytes. Edges of what is turned may be rounded otherwise.
  const same = async (what, y, height, after = 0) => {
    await settled(y, height, after).then(r => back(r.shared));
    const mine = await ask(y, height), its = await ask(y, height, false);
    if (!mine.shared) { check(what, false, JSON.stringify(mine)); back(its.shared); return mine; }
    const [n, most, ink] = mine.shared.w === its.shared.w && mine.shared.h === its.shared.h ? await compare(mine.shared, its.shared) : [-1, 255, 0];
    check(what, n >= 0 && (n === 0 || most === 1 && n < 200) && ink > 1000, `${n} bytes differ, by up to ${most}; ${mine.ms.toFixed()} ms and ${its.ms.toFixed()} ms`);
    back(mine.shared); back(its.shared); return mine;
  };

  await send('Page.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: WIDTH, height: HIGH, deviceScaleFactor: 1.5, mobile: false });
  await send('Page.navigate', { url: `http://127.0.0.1:${site.address().port}/` }); await sleep(1500);
  const early = await ask(0, 200);
  check('without a screencast there is no tape, and it says so at once', early.incomplete && early.tape === 0 && early.why === 'none' && early.ms < 500, JSON.stringify(early));
  const on = await send('Page.startScreencast', { shared: true, fromList: true, maxFramesInFlight: 2 });
  check('strips from a thread of their own are on', on.fromList === true);

  const first = await same('the first strip is the same from both threads', 0, 512);
  check('it says where it is from', first.origin?.join() === '0,0' && first.scale === 1.5 && first.tape > 0 && first.loader && first.rows && first.length > 20000, `tape ${first.tape}, length ${first.length}`);
  for (const y of [512, 1024, 2048, 3072]) await same(`the strip at ${y} is the same`, y, 512, 0);
  // A picture that comes later, below the view and in a box that had its size before: no frame changes with it.
  const told = new Promise(r => b.on.push(m => { if (m.method === 'Page.stripsChanged') r(m.params.tape); })), had = await settled(1400, 512); back(had.shared);
  await js(`document.body.insertAdjacentHTML('beforeend', '<img src="/pic.png?big&slow" style="position:absolute;left:600px;top:1500px;width:200px;height:120px">'); 1`);
  check('a change is told of', await Promise.race([told, sleep(3000)]) > had.tape);
  while (!await js('document.images[document.images.length - 1].complete')) await sleep(20);
  await sleep(700); await same('a picture that came late is on the strip', 1400, 512);
  const small = await ask(0, 3000, true, 0.25); check('a small picture of more of the page comes too', small.shared?.w === WIDTH * 1.5 * 0.25, `${small.shared?.w} by ${small.shared?.h}`); back(small.shared);
  const far = await ask(20000, 512);
  check('a strip beyond the tape is refused, with what there is', far.incomplete && far.why === 'outside' && far.area[3] > 4000, JSON.stringify(far));

  // A script that runs for 3 s: the page's thread answers nothing meanwhile.
  const spin = js('{const end = performance.now() + 3000; while (performance.now() < end); 1}'); await sleep(200);
  const times = [], from = now();
  for (let i = 0; now() - from < 2400; i++) { const r = await ask(i * 256 % 3584, 512); times.push(r.incomplete ? 1e6 : r.ms); back(r.shared); await sleep(20); }
  times.sort((p, q) => p - q);
  check('strips come while a script runs, each within 100 ms', times.length > 10 && times.at(-1) < 100, `${times.length} strips, half within ${times[times.length >> 1].toFixed()} ms, all within ${times.at(-1).toFixed()} ms`);
  await spin;
  check('and the page goes on afterwards', await js('1 + 1') === 2);

  const was = await settled(560, 512); back(was.shared);
  await js(`document.querySelector('#s1 p').textContent = 'Something else'; document.querySelector('#s1').style.background = '#fde'; 1`);
  const then = await same('after a change the strip is the new one', 560, 512, was.tape);
  check('with a later tape and other codes for its rows', then.tape > was.tape && then.rows !== was.rows);
  await js('scrollTo(0, 9000); 1'); await sleep(300);
  await same('far down the page there is a tape too', 9216, 512);
  await same('and below the view', 12288, 512);

  await send('Page.stopScreencast'); await sleep(100);
  const late = await ask(9216, 512);
  check('without the screencast there is no tape any more', late.incomplete && late.tape === 0);
  const plain = await ask(9216, 512, false); check('and the page still draws strips itself', plain.shared?.w === WIDTH * 1.5); back(plain.shared);
  await send('Page.startScreencast', { shared: true, maxFramesInFlight: 2 }); await sleep(300);
  check('who doesn\'t ask for it gets no tape', (await ask(9216, 512)).tape === 0 && frames > 3);
  const other = await b.open(`http://127.0.0.1:${site.address().port}/`);
  await b.send('Target.closeTarget', { targetId: tab.id });
  await other.send('Runtime.enable');
  check('closing the page leaves the others alone', (await other.send('Runtime.evaluate', { expression: '6 * 7' })).result.value === 42);
} catch (e) { check('no error', false, e.stack); }
reader.stdin.end(); b.stop(); site.close();
console.log(failed ? `${failed} FAILED` : 'ALL PASSED'); process.exit(failed ? 1 : 0);
