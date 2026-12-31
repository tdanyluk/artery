// A page that isn't shown rests: it is told so, its timers slow down, its animation stops, and all of it comes back.
// usage: node test/rest.mjs engine.exe
import { createServer } from 'node:http';
import { start, sleep } from './cdp.mjs';

const PAGE = `<!doctype html><title>Rest</title><p id=o>0</p><script>
window.n = { timer: 0, frame: 0, seen: [] };
setInterval(() => { n.timer++; o.textContent = n.timer; }, 10);
(function frame() { n.frame++; requestAnimationFrame(frame); })();
document.addEventListener('visibilitychange', () => n.seen.push(document.visibilityState));
window.once = 0; window.wait = () => setTimeout(() => once++, 300);
</script>`;
let fails = 0;
const check = (what, ok, why) => { if (!ok) fails++; console.log(`${ok ? 'PASS' : 'FAIL'} ${what} (${why})`); };
const site = createServer((q, r) => { r.setHeader('Content-Type', 'text/html'); r.end(PAGE); }).listen(0, '127.0.0.1');
await new Promise(ok => site.once('listening', ok));
const b = await start(process.argv[2]), p = await b.open();
await p.send('Page.enable'); await p.send('Runtime.enable');
const js = async e => (await p.send('Runtime.evaluate', { expression: e, returnByValue: true })).result.value;
// How often the timer and the animation ran in `ms`.
async function count(ms) { const a = await js('({...n})'); await sleep(ms); const z = await js('({...n})'); return { timer: z.timer - a.timer, frame: z.frame - a.frame }; }
await p.send('Page.navigate', { url: `http://127.0.0.1:${site.address().port}/` });
await sleep(800);
await p.send('Page.startScreencast', { format: 'jpeg', quality: 60 });

const before = await count(1500);
check('works while it is shown', before.timer > 40 && before.frame > 15, JSON.stringify(before));
await p.send('Page.setWebLifecycleState', { state: 'frozen' });
await sleep(300);
check('the page is told', await js('document.visibilityState + n.seen') === 'hiddenhidden', await js('document.visibilityState + " " + n.seen'));
const hidden = await count(3000);
check('timers run about once a second', hidden.timer >= 1 && hidden.timer <= 5, hidden.timer + ' in 3 s');
check('no animation', hidden.frame <= 1, hidden.frame + ' in 3 s');
await js('wait()'); await sleep(1600);
check('a single timer still comes', await js('once') === 1, await js('once'));
await p.send('Page.setWebLifecycleState', { state: 'active' });
await sleep(200);
check('told again', await js('n.seen.join()') === 'hidden,visible', await js('n.seen.join()'));
const after = await count(1500);
check('works again', after.timer > 40 && after.frame > 15, JSON.stringify(after));
console.log(`${fails} failed`);
b.stop(); site.close(); process.exit(fails);
