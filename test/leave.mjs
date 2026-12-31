// Checks that the next page arrives whole, also when the one before it is busy or its goodbye (`pagehide`) takes long.
// usage: node test/leave.mjs path/to/blood-browser.exe [rounds]   (12 rounds take about a minute)
import { createServer } from 'node:http'; import { start, sleep } from './cdp.mjs';
const [exe, rounds = '8'] = process.argv.slice(2), ROWS = 6000, SIDE = 4;
const busy = 'const busy=ms=>{const e=performance.now()+ms;while(performance.now()<e);};', forever = '<img src="/never">';
const farewell = ms => `<script>${busy}onpagehide=()=>busy(${ms})</script>`;
const kinds = {
  calm: '',
  busy: `${forever}<script>${busy}setInterval(()=>busy(25),30)</script>`,
  short: farewell(20),
  slow: farewell(150),
  'slow and busy': `${forever}${farewell(150)}<script>setInterval(()=>busy(25),30)</script>`,
};
const NAMES = { calm: 'calm page', busy: 'busy page', short: 'page with a short goodbye', slow: 'page with a slow goodbye', 'slow and busy': 'busy page with a slow goodbye' };
const next = `<!doctype html><title>next</title><body>${'<p>some text of the next page</p>\n'.repeat(ROWS)}`;
const site = createServer(async (q, r) => {
  if (q.url === '/never') return;
  r.setHeader('content-type', 'text/html'); const kind = decodeURI(q.url).match(/^\/from\/(.+)/)?.[1];
  if (kind) return r.end(`<!doctype html><title>${kind}</title><body>${kinds[kind]}`);
  for (let i = 0; i < next.length; i += 16384) { r.write(next.slice(i, i + 16384)); if (i % 49152 === 0) await sleep(15); }
  r.end();
});
await new Promise(ok => site.listen(0, '127.0.0.1', ok));
const at = `http://127.0.0.1:${site.address().port}`, c = await start(exe, {}, true); let failed = 0;
const within = (p, ms, other) => Promise.race([p, sleep(ms).then(() => other)]);

async function leave(kind, cast) {
  const t = await c.open(), hear = m => { if (m.sessionId === t.session && m.method === 'Page.screencastFrame') t.send('Page.screencastFrameAck', { sessionId: m.params.sessionId }).catch(() => {}); };
  c.on.push(hear); await t.send('Page.enable'); if (cast) await t.send('Page.startScreencast', { format: 'jpeg', quality: 60, maxFramesInFlight: 2 });
  await t.send('Page.navigate', { url: `${at}/from/${kind}` }); await sleep(350 + Math.random() * 60);
  await within(t.send('Page.navigate', { url: `${at}/next` }), 4000); await sleep(700);
  const r = await within(t.send('Runtime.evaluate', { expression: 'document.readyState+" "+document.querySelectorAll("p").length', returnByValue: true }).then(x => x.result.value, e => e.message), 1500, 'no answer');
  c.on.splice(c.on.indexOf(hear), 1); c.send('Target.closeTarget', { targetId: t.id }).catch(() => {}); return r;
}
for (const cast of [false, true]) for (const kind of Object.keys(kinds)) {
  const got = []; for (let i = 0; i < +rounds; i += SIDE) got.push(...await Promise.all(Array.from({ length: SIDE }, () => leave(kind, cast))));
  const bad = got.filter(g => g !== `complete ${ROWS}`); if (bad.length) failed++;
  console.log(`${bad.length ? 'FAIL' : 'PASS'} after a ${NAMES[kind]}${cast ? ' with pictures' : ''}: ${got.length - bad.length} of ${got.length} whole${bad.length ? `; else: ${[...new Set(bad)].slice(0, 4).join(', ')}` : ''}`);
}
console.log(`${failed} failed`); c.stop(); process.exit(failed ? 1 : 0);
