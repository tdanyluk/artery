// Plays an agent in the window for agents: reads its address from a file, looks at its tab, opens one and closes it.
// usage: node test/agent.mjs agent-address.txt http://127.0.0.1:port/   (test/extras.ps1 starts it)
import { readFileSync } from 'node:fs'; import { connect, sleep } from './cdp.mjs';
const url = readFileSync(process.argv[2], 'utf8').trim(), page = process.argv[3];
const check = (name, good, more) => console.log(good ? 'PASS' : 'FAIL', 'an agent', name, good ? '' : JSON.stringify(more));
const b = await connect(url), pages = async () => (await b.send('Target.getTargets')).targetInfos.filter(t => t.type === 'page');
const before = await pages(); check('sees the tab', before.some(t => t.url === page), before);
const s = (await b.send('Target.attachToTarget', { targetId: before.find(t => t.url === page).targetId, flatten: true })).sessionId;
const ask = async (e, to) => (await b.send('Runtime.evaluate', { expression: e, returnByValue: true }, to)).result.value;
check('reads it', (await ask('document.querySelector("h1").textContent', s)).startsWith('The harbour'));
const size = await ask('innerWidth + "x" + innerHeight', s);
const p = await b.open(`${page}short`); await sleep(1500);
check('opens another', (await pages()).some(t => t.url.endsWith('/short')) && await ask('document.title', p.session) === 'short', await pages());
const extra = await b.open(`${page}short?2`); await sleep(1200); await b.send('Target.closeTarget', { targetId: extra.id }); await sleep(600);
check('closes one', (await pages()).length === before.length + 1, await pages());
check('leaves the size of the page alone', await ask('innerWidth + "x" + innerHeight', s) === size, size);
const wrong = await connect(url.replace(/token=.*/, 'token=' + 'x'.repeat(32))).then(() => true, () => false); check('with a wrong password gets nowhere', !wrong);
b.ws.close(); process.exit(0);
