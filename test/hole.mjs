// Checks the holes for videos that the window plays: see-through pixels, what lies over them, frames, and the list of places.
// usage: node test/hole.mjs engine.exe   (some seconds)
import { inflateSync } from 'node:zlib'; import { start, sleep } from './cdp.mjs'; import { site, checks, visit } from './site.mjs';

const exe = process.argv[2] ?? 'dist/engine/blood-browser.exe', { check, end } = checks();
/** The pixels of an RGBA or RGB PNG without interlacing. */
function png(text) {
  const b = Buffer.from(text, 'base64'), w = b.readUInt32BE(16), h = b.readUInt32BE(20), n = b[25] === 6 ? 4 : 3, parts = [];
  for (let i = 8; i < b.length;) { const len = b.readUInt32BE(i); if (b.toString('latin1', i + 4, i + 8) === 'IDAT') parts.push(b.subarray(i + 8, i + 8 + len)); i += 12 + len; }
  const d = inflateSync(Buffer.concat(parts)), row = w * n, px = Buffer.alloc(row * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < row; x++) {
    const a = x >= n ? px[y * row + x - n] : 0, u = y ? px[(y - 1) * row + x] : 0, c = x >= n && y ? px[(y - 1) * row + x - n] : 0, p = a + u - c;
    const best = Math.abs(p - a) <= Math.abs(p - u) && Math.abs(p - a) <= Math.abs(p - c) ? a : Math.abs(p - u) <= Math.abs(p - c) ? u : c;
    px[y * row + x] = d[y * (row + 1) + 1 + x] + [0, a, u, (a + u) >> 1, best][d[y * (row + 1)]];
  }
  return (x, y) => { const at = y * row + x * n; return [px[at], px[at + 1], px[at + 2], n === 4 ? px[at + 3] : 255]; };
}
const near = (p, want) => p.every((v, i) => Math.abs(v - want[i]) <= 2), CLEAR = [0, 0, 0, 0], WHITE = [255, 255, 255, 255];
const s = await site({
  '/': `<!doctype html><title>V</title><style>body{margin:0;height:3000px;background:#fff}video,i{position:absolute;display:block}i{width:50px;height:50px}</style>
<video id=v blood-played="3 200 100" style="left:20px;top:20px;width:200px;height:140px;background:#00f"></video><video id=w style="left:20px;top:300px;width:100px;height:100px;background:#0a0"></video>
<i style="left:20px;top:60px;background:#f00"></i><i style="left:100px;top:60px;background:rgba(255,0,0,.5)"></i><div style="opacity:.99"><video blood-played="4 1 1" style="left:20px;top:200px;width:60px;height:60px"></video></div>
<iframe src="/in" style="position:absolute;left:300px;top:20px;width:200px;height:200px;border:0"></iframe>`,
  '/in': `<!doctype html><body style="margin:0;background:#ff0"><video blood-played="3 1 1" style="display:block;margin:50px;width:100px;height:100px"></video>`,
});
const c = await start(exe, {}, true);
try {
  const t = await visit(c, `${s.base}/`); await t.until(`document.title==='V'`); await sleep(500);
  const frames = []; c.on.push(m => { if (m.method === 'Page.screencastFrame') { frames.push(m.params); t.send('Page.screencastFrameAck', { sessionId: m.params.sessionId }).catch(() => {}); } });
  const cast = async more => { await t.send('Page.stopScreencast'); frames.length = 0; await t.send('Page.startScreencast', { format: 'png', ...more }); for (let i = 0; i < 100 && !frames.length; i++) await sleep(50); return frames.at(-1); };
  const old = await cast({}), was = png(old.data); check('without the option videos are black, as before', near(was(200, 100), [0, 0, 0, 255]) && old.metadata.video?.length === 4 && !old.metadata.videos);
  const f = await cast({ hole: true }), at = png(f.data), list = f.metadata.videos ?? [];
  check('the picture of a video is see-through', near(at(200, 100), CLEAR), at(200, 100).join());
  check('beside it is the page', near(at(240, 100), WHITE) && near(at(150, 30), [0, 0, 255, 255]), at(150, 30).join());
  check('what lies over it hides it', near(at(30, 70), [255, 0, 0, 255])); const half = at(110, 70); check('or blends with it', half[0] >= 250 && Math.abs(half[3] - 128) <= 2, half.join());
  check('no page shows below a group', at(50, 230)[3] <= 4, at(50, 230).join()); check('a video without the mark stays', near(at(50, 350), [0, 170, 0, 255]), at(50, 350).join());
  check('a hole in a frame goes through', near(at(400, 120), CLEAR) && near(at(320, 40), [255, 255, 0, 255]), at(400, 120).join());
  check('the list names them', list.length === 3 && !f.metadata.video && !('open' in f.metadata), JSON.stringify(list));
  const own = list.find(v => v.frameId === t.id && v.element === 3), inside = list.find(v => v.frameId !== t.id);
  check('with the places of their pictures', `${own?.box}` === '20,40,200,100' && `${inside?.box}` === '350,70,100,100' && own.node > 0);
  await t.js('scrollTo(0,30)'); await sleep(500); const moved = png((await cast({ hole: true })).data); check('scrolled, the hole is where the video is', near(moved(200, 20), CLEAR) && near(moved(200, 115), [0, 0, 255, 255]));
  const strip = await t.send('Page.captureScreenshot', { shared: true, clip: { x: 0, y: 20, width: 600, height: 400, scale: .5 } });
  check('a strip lists them in its own pixels', `${strip.videos?.find(v => v.frameId === t.id && v.element === 3)?.box}` === '10,10,100,50'); await t.send('Page.releasePicture', { name: strip.shared.name });
  check('JPEG is refused', await t.send('Page.startScreencast', { format: 'jpeg', hole: true }).then(() => false, () => true));
} finally { c.stop(); s.stop(); }
end();
