"""Local test site. Pages report what happened to them, and /log returns the reports."""
import json, sys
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
<script>addEventListener('scroll',()=>say('scroll:'+Math.round(scrollY)));say('size:'+innerWidth+'x'+innerHeight+'@'+devicePixelRatio)</script>"""
TWO = f"<!doctype html><title>Page two</title>{STYLE}{REPORT}<h1>Page two</h1><script>say('two')</script>"

ANIM = f"""<!doctype html><title>Animation</title>{REPORT}<body style="margin:0"><div id=b style="width:300px;height:200px"></div>
<p style="font:16px sans-serif">{'Some ordinary text to draw. ' * 150}</p>
<script>let n=0,t0=performance.now();function f(){{n++;b.style.background=`rgb(${{(n*40)%256}},${{(n*8)%256}},90)`;
if(n%60==0){{say('raf:'+Math.round(60000/(performance.now()-t0)));t0=performance.now()}}requestAnimationFrame(f)}}f()</script>"""

class H(BaseHTTPRequestHandler):
    def do_GET(self):
        from urllib.parse import unquote
        kind, body = "text/html", ""
        if self.path == "/": body = ONE
        elif self.path == "/two": body = TWO
        elif self.path == "/anim": body = ANIM
        elif self.path.startswith("/say?"): LOG.append(unquote(self.path[5:]))
        elif self.path == "/log": kind, body = "application/json", json.dumps(LOG)
        data = body.encode()
        self.send_response(200); self.send_header("Content-Type", kind); self.send_header("Content-Length", str(len(data))); self.end_headers()
        self.wfile.write(data)
    def log_message(self, *a): pass

ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
