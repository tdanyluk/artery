"""A page with a video and a sound for test/media.ps1. Pages report to /say, and /log returns the reports. usage: media.py PORT
With CLIP set, the videos are that file."""
import json, os, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote

LOG = []
CLIP = open(os.environ.get("CLIP") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "clip.mp4"), "rb").read()
PAGE = """<!doctype html><title>Media</title><style>body{margin:0;height:3000px;font:20px sans-serif;background:#fff}
button{position:absolute;left:600px;width:240px;height:50px;font-size:20px}video{position:absolute;left:40px;top:60px;background:#eee}</style>
<video id=v width=480 height=270 src="/clip.mp4" muted loop></video><audio id=s src="/clip.mp4"></audio>
<button style="top:60px" onclick="v.paused?v.play():v.pause()">Play or pause</button>
<button style="top:140px" onclick="v.currentTime=v.duration/2">Half</button>
<button style="top:220px" onclick="s.volume=.02;s.play().then(()=>say('sound resolved'),e=>say('sound '+e.name))">Sound</button>
<button style="top:300px" onclick="v.src='/clip.mp4?'+ ++n;v.play().catch(()=>0)">Next</button>
<script>let n=0;const say=t=>fetch('/say?'+encodeURIComponent(t));
for(const k of ['loadedmetadata','playing','pause','seeked','error'])for(const x of [v,s])x.addEventListener(k,()=>say(x.id+' '+k+' '+x.currentTime.toFixed(2)+' '+(x.videoWidth||0)+'x'+(x.videoHeight||0)+' '+(x.error?'code '+x.error.code+' '+x.error.message:'')));
let last='';setInterval(()=>{const t='time '+v.currentTime.toFixed(2)+' '+s.currentTime.toFixed(2);if(t!=last)say(last=t)},250)</script>"""

# A player's own controls over its video: a solid bar and one the picture shines through. The same again in a frame.
PLAYER = """<!doctype html><title>Player</title><style>body{margin:0;background:#fff}div{position:absolute;top:195px;width:160px;height:55px}</style>
<video id=v width=480 height=270 src="/clip.mp4" muted loop autoplay></video>
<div style="left:0;background:rgb(0,200,0)" onclick="document.title='Bar'"></div><div style="left:160px;background:rgba(255,0,0,.5)"></div>
<script>v.onplaying=()=>{top.document.title='Playing'}</script>"""
# Videos between rows of pixels, on white: nothing black may show around them while the page scrolls.
EDGES = """<!doctype html><title>Edges</title><style>body{margin:0;height:6000px;background:#fff}video{position:absolute;left:40.3px;width:480.4px;height:270.3px;object-fit:fill}</style>
<video style="top:130.3px" src="/clip.mp4" muted loop autoplay onplaying="document.title='Playing'"></video><video style="top:460.7px" src="/clip.mp4" muted loop autoplay></video>"""
# For test/video.ps1: a bar that stays above a video (A) that slides below it, a video that stays in place (B), one that
# waits behind its poster (C), a mark that the page made up, a video in another site's frame, and a sound's controls.
# One layer over the video is black, half see-through and can be taken off with a click.
VIDEO = """<!doctype html><title>Video</title><style>body{margin:0;height:9000px;background:#fff}body>*{position:absolute}video{display:block}
#bar{position:fixed;left:0;top:0;width:700px;height:60px;background:rgb(0,0,200);z-index:9}#b{position:fixed;left:720px;top:0;width:320px;height:180px}
#dim{left:280px;top:100px;width:240px;height:270px;background:rgba(0,0,0,.5)}iframe{border:0;width:320px;height:180px}</style><div id=bar></div>
<video id=a width=480 height=270 style="left:40px;top:100px" src="/clip.mp4" muted loop autoplay controls></video><div id=dim onclick="a.pause();this.style.display='none';document.title='Bare'"></div>
<video id=b src="/clip.mp4" muted loop autoplay></video><video id=c width=240 height=135 style="left:40px;top:400px" src="/clip.mp4" muted onclick="c.play();document.title='Started'"></video>
<video blood-played="1 64 36" width=160 height=90 style="left:300px;top:400px"></video><iframe src="http://localhost:PORT/other" style="left:720px;top:200px"></iframe>
<audio id=s controls src="/clip.mp4" style="left:300px;top:500px;width:300px;height:54px"></audio><p style="left:40px;top:600px;font:60px sans-serif">TEXT</p>
<script>const k=document.createElement('canvas');k.width=k.height=8;const x=k.getContext('2d');x.fillStyle='rgb(200,0,200)';x.fillRect(0,0,8,8);c.poster=k.toDataURL();a.onplaying=()=>document.title='Playing'</script>""".replace("TEXT", "Words below. " * 300)
OTHER = "<!doctype html><body style='margin:0'><video width=320 height=180 src=/free.mp4 muted loop autoplay></video>"
# A large video in a page that slides, to measure how long the window takes.
LARGE = """<!doctype html><title>Large</title><style>body{margin:0;background:#fff;font:20px sans-serif}video{display:block;width:100vw;height:56.25vw}</style>
<video src="/clip.mp4" muted loop autoplay onplaying="document.title='Playing'"></video><p>TEXT</p>""".replace("TEXT", "Words below. " * 9000)
FRAME = "<!doctype html><title>Frame</title><body style='margin:0'><iframe src=/player style='position:absolute;left:100px;top:60px;width:480px;height:270px;border:0'></iframe>"

class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def do_GET(self):
        if self.path.split("?")[0] in ("/clip.mp4", "/free.mp4"): return self.clip()
        if self.path.startswith("/say?"): LOG.append(unquote(self.path[5:]))
        kind, body = ("application/json", json.dumps(LOG)) if self.path == "/log" else ("text/html", {"/": PAGE, "/player": PLAYER, "/edges": EDGES, "/frame": FRAME, "/video": VIDEO.replace("PORT", sys.argv[1]), "/other": OTHER, "/large": LARGE}.get(self.path, ""))
        self.answer(200, kind, body.encode(), [("Set-Cookie", "key=secret; HttpOnly; SameSite=Lax; Path=/")] if kind == "text/html" else [])
    def clip(self):
        if self.path != "/free.mp4" and "key=secret" not in self.headers.get("Cookie", ""): LOG.append("clip without its cookie"); return self.answer(403, "text/plain", b"")
        asked = self.headers.get("Range")
        a, b = (asked.split("=")[1].split("-") if asked else ("0", ""))
        a, b = int(a), min(int(b or len(CLIP) - 1), len(CLIP) - 1)
        self.answer(206 if asked else 200, "video/mp4", CLIP[a:b + 1], [("Content-Range", f"bytes {a}-{b}/{len(CLIP)}")] if asked else [])
    def answer(self, status, kind, data, more=[]):
        self.send_response(status)
        for k, v in [("Content-Type", kind), ("Content-Length", str(len(data))), ("Accept-Ranges", "bytes"), *more]: self.send_header(k, v)
        self.end_headers()
        try: self.wfile.write(data)
        except OSError: pass
    def log_message(self, *a): pass

ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
