"""A page with a video and a sound for test/media.ps1. Pages report to /say, and /log returns the reports. usage: media.py PORT"""
import json, os, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote

LOG = []
CLIP = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "clip.mp4"), "rb").read()
PAGE = """<!doctype html><title>Media</title><style>body{margin:0;height:3000px;font:20px sans-serif;background:#fff}
button{position:absolute;left:600px;width:240px;height:50px;font-size:20px}video{position:absolute;left:40px;top:60px;background:#eee}</style>
<video id=v width=480 height=270 src="/clip.mp4" muted loop></video><audio id=s src="/clip.mp4"></audio>
<button style="top:60px" onclick="v.paused?v.play():v.pause()">Play or pause</button>
<button style="top:140px" onclick="v.currentTime=v.duration/2">Half</button>
<button style="top:220px" onclick="s.volume=.02;s.play().then(()=>say('sound resolved'),e=>say('sound '+e.name))">Sound</button>
<script>const say=t=>fetch('/say?'+encodeURIComponent(t));
for(const k of ['loadedmetadata','playing','pause','seeked','error'])for(const x of [v,s])x.addEventListener(k,()=>say(x.id+' '+k+' '+x.currentTime.toFixed(2)+' '+(x.videoWidth||0)+'x'+(x.videoHeight||0)+' '+(x.error?x.error.message:'')));
let last='';setInterval(()=>{const t='time '+v.currentTime.toFixed(2)+' '+s.currentTime.toFixed(2);if(t!=last)say(last=t)},250)</script>"""

# A player's own controls over its video: a solid bar and one the picture shines through. The same again in a frame.
PLAYER = """<!doctype html><title>Player</title><style>body{margin:0;background:#fff}div{position:absolute;top:195px;width:160px;height:55px}</style>
<video id=v width=480 height=270 src="/clip.mp4" muted loop autoplay></video>
<div style="left:0;background:rgb(0,200,0)" onclick="document.title='Bar'"></div><div style="left:160px;background:rgba(255,0,0,.5)"></div>
<script>v.onplaying=()=>{top.document.title='Playing'}</script>"""
# Videos between rows of pixels, on white: nothing black may show around them while the page scrolls.
EDGES = """<!doctype html><title>Edges</title><style>body{margin:0;height:6000px;background:#fff}video{position:absolute;left:40.3px;width:480.4px;height:270.3px;object-fit:fill}</style>
<video style="top:130.3px" src="/clip.mp4" muted loop autoplay onplaying="document.title='Playing'"></video><video style="top:460.7px" src="/clip.mp4" muted loop autoplay></video>"""
FRAME = "<!doctype html><title>Frame</title><body style='margin:0'><iframe src=/player style='position:absolute;left:100px;top:60px;width:480px;height:270px;border:0'></iframe>"

class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def do_GET(self):
        if self.path == "/clip.mp4": return self.clip()
        if self.path.startswith("/say?"): LOG.append(unquote(self.path[5:]))
        kind, body = ("application/json", json.dumps(LOG)) if self.path == "/log" else ("text/html", {"/": PAGE, "/player": PLAYER, "/edges": EDGES, "/frame": FRAME}.get(self.path, ""))
        self.answer(200, kind, body.encode(), [("Set-Cookie", "key=secret; HttpOnly; SameSite=Lax; Path=/")] if self.path in ("/", "/player", "/edges", "/frame") else [])
    def clip(self):
        if "key=secret" not in self.headers.get("Cookie", ""): LOG.append("clip without its cookie"); return self.answer(403, "text/plain", b"")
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
