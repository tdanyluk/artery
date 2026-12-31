// Work for idle moments also gets its turn on a page whose timers never pause, and timers that set one another keep apart.
import { start, sleep } from './cdp.mjs'
const c = await start(process.argv[2] ?? 'engine/out/blood-browser.exe', {}, true); let fails = 0
setTimeout(() => { console.log('FAIL timed out'); c.stop(); process.exit(1) }, 20000)
const run = async (what, busy, most) => {
  const t = await c.open()
  await t.send('Page.navigate', { url: 'data:text/html,' + encodeURIComponent(`<!doctype html><script>n=0;ticks=0;const go=()=>requestIdleCallback(()=>{n++;go()});go();${busy}</script>`) })
  await sleep(2000)
  const [n, ticks] = JSON.parse((await t.send('Runtime.evaluate', { expression: 'JSON.stringify([n,ticks])', returnByValue: true })).result.value)
  if (n >= 10 && ticks >= 100 && ticks <= most) console.log('ok', what); else { fails++; console.log(`FAIL ${what}: idle work ran ${n} times, timers ${ticks} times`) }
}
await Promise.all([run('timers', 'const f=()=>{ticks++;setTimeout(f,0)};f()', 700), run('messages', 'const c=new MessageChannel;c.port1.onmessage=()=>{ticks++;setTimeout(()=>c.port2.postMessage(0),0)};c.port2.postMessage(0)', 1e9)])
c.stop(); console.log(`${fails} failed`); process.exit(fails)
