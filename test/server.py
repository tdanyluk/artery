"""Local test site. Pages report what happened to them, and /log returns the reports."""
import json, random, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

LOG = []
STYLE = "<style>body{font:20px sans-serif;margin:0;background:#fff}button,input,a{position:absolute;left:40px;width:300px;height:50px;font-size:20px}</style>"
REPORT = "<script>const say=t=>fetch('/say?'+encodeURIComponent(t));</script>"
ONE = f"""<!doctype html><title>Page one</title>{STYLE}{REPORT}
<div style="position:absolute;top:10px;left:40px;color:#b00">Artery test page</div>
<button style="top:60px" onclick="say('click')">Click me</button>
<input style="top:140px" id=i oninput="say('input:'+this.value)" onkeydown="if(event.key=='Enter')say('enter')">
<a style="top:220px;background:#cfc" href="/two">Go to page two</a>
<div style="height:4000px;background:linear-gradient(#fff,#88f)"></div>
<script>for(const k of ['mousedown','mouseup'])addEventListener(k,e=>say(k+':'+Math.round(e.clientX)+','+Math.round(e.clientY)+' '+e.target.tagName),true);addEventListener('scroll',()=>say('scroll:'+Math.round(scrollY)));say('size:'+innerWidth+'x'+innerHeight+'@'+devicePixelRatio)</script>"""
TWO = f"<!doctype html><title>Page two</title>{STYLE}{REPORT}<h1>Page two</h1><script>say('two')</script>"

LINKS = f"<!doctype html><title>Links</title>{STYLE}{REPORT}<a style='top:60px;background:#cfc' target=_blank href='/two'>Page two in a new tab</a><button style='top:140px' onclick=\"window.open('/two?script')\">Open from a script</button><script>say('links')</script>"

OWN = f"<!doctype html><title>Mine</title>{STYLE}{REPORT}<script>addEventListener('contextmenu', e => {{ e.preventDefault(); document.title = 'Own menu' }})</script>"
# As video players do: the event goes no further than the picture, so nothing else on the page hears of it.
PLAYER = f"<!doctype html><title>Player</title>{STYLE}{REPORT}<div id=v style='height:600px'></div><script>v.addEventListener('contextmenu', e => {{ e.preventDefault(); e.stopPropagation(); document.title = 'Video menu' }})</script>"
# Goes back in the history when it's clicked, and says so when it is still there afterwards.
STAY = "<!doctype html><title>Stay</title><p>Click anywhere.</p><script>addEventListener('click', () => { history.back(); setTimeout(() => document.title = 'Still here', 300) })</script>"

ANIM = f"""<!doctype html><title>Animation</title>{REPORT}<body style="margin:0"><div id=b style="width:300px;height:200px"></div>
<p style="font:16px sans-serif">{'Some ordinary text to draw. ' * 150}</p>
<script>let n=0,t0=performance.now();function f(){{n++;b.style.background=`rgb(${{(n*40)%256}},${{(n*8)%256}},90)`;
if(n%60==0){{say('raf:'+Math.round(60000/(performance.now()-t0)));t0=performance.now()}}requestAnimationFrame(f)}}f()</script>"""

# Signs in some time after it has loaded, as a page does that talks to its server.
LATE = "<!doctype html><title>Not yet</title><p>Signing in<script>setTimeout(() => { document.cookie = 'late=1; max-age=86400; path=/'; localStorage.late = '1'; document.title = 'Signed in late' }, 1500)</script>"

# Coloured pages, so that an empty picture can be told from a page. Each has a slow stylesheet, and every third is slow itself.
def quick(n):
    color = ("#ffd9a0", "#a0d9ff", "#c0f0b0", "#f0b0e0")[n % 4]
    rows = "".join(f"<p style='margin:6px 40px;font:16px sans-serif'>Row {i} of page {n}. {'Some ordinary text to draw. ' * 6}</p>" for i in range(150))
    return f"""<!doctype html><title>Quick {n}</title><link rel=stylesheet href="/slow.css?{n}">
<body style="margin:0;background:{color}"><a href="/quick/{n + 1}" style="display:block;height:160px;background:#357;color:#fff;font:40px sans-serif">Page {n}: click for the next one</a>{rows}"""

# Two columns of coloured bands that spell out how far down the page they are (scroll.cs reads them), a header and a side box that stay in place.
def bands():
    level, out = (30, 95, 165, 235), []
    for i in range(3000):
        a, b = i % 64, i // 64
        out.append("".join(f"<b style='left:{x}px;background:rgb({level[n % 4]},{level[n // 4 % 4]},{level[n // 16]})'></b>" for x, n in ((100, a), (140, b))) + f"<i>Line {i} of the long page</i>")
    return """<!doctype html><title>Scroll 0</title><style>body{margin:0;font:12px sans-serif;background:#eee}p{margin:0;height:16px;position:relative}b{position:absolute;width:40px;height:16px}i{position:absolute;left:220px}
#top{position:fixed;top:0;left:0;right:0;height:32px;background:#f0f}#side{position:fixed;right:40px;top:200px;width:120px;height:120px;background:#0aa}</style><div id=top></div><div id=side></div><script>let ran=0;const say=()=>{document.title='Scroll '+Math.round(scrollY)+(ran?' ran '+ran:'')};onscroll=say;const busy=()=>{const end=performance.now()+3000;while(performance.now()<end);ran++;say()};onclick=e=>{if(e.clientY<32)busy()};if(location.search)onload=()=>setTimeout(busy,200)</script>""" + "".join(f"<p>{x}</p>" for x in out)

# A list and a wide box that scroll by themselves, one that hides its bar, and a sticky line. The title says how far each is.
FIND = """<!DOCTYPE html><title>at 0</title><body style="margin:20px;font:16px sans-serif"><div style="height:1500px">Some words to look through.</div>
<p>First <b>needle</b> here</p><button style="position:fixed;left:40px;top:200px;width:300px;height:60px" onclick="window.hit=1">Click me</button><input id=field style="position:fixed;left:40px;top:290px;width:300px;height:40px"><a href="/empty" style="position:fixed;left:40px;top:360px">Elsewhere</a><div style="height:1200px"></div><p>Another needle there</p><div style="height:900px"></div><script>
setInterval(() => { const s = getSelection(), n = String(s) == 'needle' ? (s.anchorNode.parentNode.localName == 'b' ? 1 : 2) : 0
  document.title = 'at ' + Math.round(scrollY) + ' ' + (n ? 'needle ' + n : 'none') + ' wide ' + innerWidth + (window.hit ? ' clicked' : '') + (field.value ? ' typed ' + field.value : '') }, 100)</script>"""
# Counts how often it was loaded, and tells where it is and what was typed.
NAP = """<!doctype html><title>?</title><style>body{margin:0;height:5000px;background:linear-gradient(#fff,#88f)}input{position:fixed;left:40px;top:60px;width:300px;height:50px}</style><input id=i>
<script>if (location.search == '?a') window.big = new Float64Array(3e7).fill(1.5); const k = 'n' + location.search, n = localStorage[k] = +(localStorage[k] || 0) + 1; setInterval(() => document.title = 'Nap ' + n + ' at ' + Math.round(scrollY) + ' ' + i.value + '.', 100)</script>"""
SECRET = """<title>Empty</title><body style="margin:0"><style>input{position:absolute;left:40px;width:300px;height:30px}</style><input style="top:300px"><input type=password style="top:400px" oninput="document.title='Typed '+value.length">"""
KEEPS = "<!doctype html><title>?</title><script>document.title = localStorage.seen ? 'Seen before' : 'New here'; localStorage.seen = 1</script>"

# What makes scrolling hard, all at once: a header that hides on the way down, text pushed down by pictures that come late,
# scripts that keep the page busy, and comments that never end.
def hard():
    # No two stories look alike, or the film test takes one for the next.
    some, words = random.Random(1), "river stone window garden letter market winter silver bridge morning paper island yellow travel quiet engine forest story".split()
    def story(n): return f"<article><h3>Story {n}</h3><div class=late style='--c:{some.randrange(360)}'></div><p>{' '.join(some.choices(words, k=70))}</p></article>"
    rows = "".join(map(story, range(80)))
    return f"""<!doctype html><title>Hard</title><style>body{{margin:0;font:16px sans-serif;background:#fff}}article{{margin:0 260px 24px}}
header{{position:fixed;top:0;left:0;right:0;height:56px;background:#246;color:#fff;transition:transform .2s;z-index:2}}header.off{{transform:translateY(-100%)}}
#see{{position:fixed;inset:0;pointer-events:none;opacity:0;background:#000}}.late.in{{height:120px;background:repeating-linear-gradient(calc(var(--c,40)*1deg),hsl(var(--c,40) 80% 70%) 0 30px,#fc8 30px 55px)}}</style>
<header id=bar>Artery</header><div id=see></div><main id=all>{rows}</main><script>
let last = 0, n = 0; const W = {json.dumps(words)}, said = n => [...Array(40).keys()].map(i => W[(n * 7 + i * i * (n + 3)) % W.length]).join(' '); const late = [...document.querySelectorAll('.late')];
addEventListener('scroll', () => {{ bar.className = scrollY > last ? 'off' : ''; last = scrollY;
  if (scrollY + innerHeight > document.documentElement.scrollHeight - 1500) for (let i = 0; i < 20; i++) {{ const p = document.createElement('article'); p.innerHTML = '<h3>Comment ' + ++n + '</h3><p>' + said(n) + '</p>'; all.append(p) }} }});
setInterval(() => {{ const x = late.shift(); if (x) x.className = 'late in' }}, 150);
setInterval(() => {{ const end = performance.now() + 60; while (performance.now() < end); }}, 180);</script>"""

BOXES = """<!doctype html><title>0 0 0</title><style>body{margin:0;font:16px sans-serif;background:#fff}
.box{position:absolute;left:40px;overflow:auto;border:1px solid #aaa}#a{top:20px;width:400px;height:200px}
#b{top:250px;width:400px;height:80px}#b div{width:1600px;height:40px;background:linear-gradient(90deg,#fc8,#8cf)}
#c{left:500px;top:20px;width:300px;height:200px;scrollbar-width:none}#d{left:500px;top:250px;width:300px;height:200px;scrollbar-color:#c03 #fdd}
.box p{margin:0;height:40px}</style><div class=box id=a></div><div class=box id=b><div>wide</div></div><div class=box id=c></div><div class=box id=d></div>
<script>for(const k of 'acd')for(let i=1;i<=30;i++)document.getElementById(k).append(Object.assign(document.createElement('p'),{textContent:'line '+i}))
let clicks=0;const far=e=>Math.round(100*(e.scrollTop+e.scrollLeft)/Math.max(e.scrollHeight-e.clientHeight,e.scrollWidth-e.clientWidth))
const tell=()=>document.title=far(a)+' '+far(b)+' '+clicks;addEventListener('scroll',tell,true);addEventListener('mousedown',()=>{clicks++;tell()})</script>"""

def bar(dark):
    """A long page that writes into its title where it is and what it heard of the mouse."""
    colors = "#16181d;color:#ddd" if dark else "#fff;color:#222"
    lines = "".join(f"<h2>Part {n}</h2><p>{'Some text to scroll past. ' * 24}</p>" for n in range(60))
    return f"""<!doctype html><title>0 heard 0</title><body style="background:{colors};font:16px sans-serif;margin:24px 40px">{lines}<script>
let heard = 0; const tell = () => document.title = Math.round(100 * scrollY / (document.documentElement.scrollHeight - innerHeight)) + ' heard ' + heard;
addEventListener('scroll', tell); for (const k of ['mousedown', 'mouseup', 'click']) addEventListener(k, () => {{ heard++; tell(); }}, true);
</script>"""


FILES = """<!doctype html><title>Files</title><style>body{margin:0}a,input{position:absolute;left:0;width:300px;height:60px;display:block}</style>
<a href="/report.bin" download style="top:0;background:#8cf">Get the report</a><input type="file" id="f" style="top:80px;background:#fc8">
<script>f.onchange = async () => { const x = f.files[0]; document.title = 'got ' + x.name + ' ' + x.size + ' ' + (await x.text()) }</script>"""
ASKS = f"""<!doctype html><title>Asks</title>{STYLE}<button style="position:absolute;left:0;top:0;width:200px;height:100px" onclick="document.title='name '+prompt('What is your name?','nobody')+(confirm('Is that right?')?' yes':' no');alert('Thank you');document.title+=' done'">Ask</button>"""

class H(BaseHTTPRequestHandler):
    def do_GET(self):
        from urllib.parse import unquote
        kind, body = "text/html", ""
        if self.path == "/": body = ONE
        elif self.path in ("/two", "/two?script"): body = TWO
        elif self.path == "/links": body = LINKS
        elif self.path == "/own": body = OWN
        elif self.path == "/player": body = PLAYER
        elif self.path == "/stay": body = STAY
        elif self.path == "/anim": body = ANIM
        elif self.path in ("/bar?light", "/bar?dark"): body = bar(self.path.endswith("dark"))
        elif self.path == "/boxes": body = BOXES
        elif self.path == "/find": body = FIND
        elif self.path == "/keeps": body = KEEPS
        elif self.path == "/secret": body = SECRET
        elif self.path.startswith("/nap"): body = NAP
        elif self.path == "/late": body = LATE
        elif self.path == "/hard": body = hard()
        elif self.path == "/empty": body = "<!doctype html><title>Nothing</title><script>onclick = () => document.title = 'Heard it'</script>"
        elif self.path == "/asks": body = ASKS
        elif self.path == "/files": body = FILES
        elif self.path == "/report.bin": kind, body = "application/octet-stream", "report " * 40000
        elif self.path.startswith("/say?"): LOG.append(unquote(self.path[5:]))
        elif self.path.startswith("/slow.css"): time.sleep(0.25); kind = "text/css"
        elif self.path.startswith("/quick/"):
            n = int(self.path[7:]); body = quick(n)
            if n % 3 == 0: time.sleep(0.5)
        elif self.path in ("/in", "/who"): body = f"<!doctype html><title>I am {self.headers.get('Cookie', 'nobody')}</title><p>Signing in"
        elif self.path.split("?")[0] == "/bands": body = bands()
        elif self.path == "/log": kind, body = "application/json", json.dumps(LOG)
        data = body.encode()
        self.send_response(200); self.send_header("Content-Type", kind); self.send_header("Content-Length", str(len(data)))
        if self.path == "/in":
            self.send_header("Set-Cookie", "user=tester; Max-Age=86400; Path=/; HttpOnly"); self.send_header("Set-Cookie", "once=1; Path=/")
        self.end_headers(); self.wfile.write(data)
    def log_message(self, *a): pass

ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
