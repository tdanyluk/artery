"""A page with a photo, a sound and a video. /log lists what was asked for and what the page reported."""
import http.server, pathlib, sys
FILES = pathlib.Path(__file__).parent; LOG = []
PAGE = b"""<!doctype html><title>Switches</title><body style="background:#cfc"><script>
const say = t => fetch('/say?' + t);
const watch = (e, n) => { for (const t of ['load', 'error', 'playing']) e.addEventListener(t, () => say(n + '-' + t)); document.body.append(e); };
const img = new Image(); watch(img, 'photo'); img.src = '/photo.png';
const v = document.createElement('video'); v.muted = true; v.width = 400; watch(v, 'video'); v.src = '/video.mp4'; v.play().catch(() => {});
const s = new Audio(); s.muted = true; watch(s, 'audio'); s.src = '/audio.mp4'; s.play().catch(() => {});
</script><noscript><img src=/noscript.png></noscript><iframe src=/frame></iframe>"""
FRAME = b"<script>fetch('/say?frame')</script>In a frame"
SEND = {'/': ('text/html', PAGE), '/frame': ('text/html', FRAME), '/photo.png': ('image/png', (FILES / '../docs/memory-10-tabs.png').read_bytes()),
        '/video.mp4': ('video/mp4', (FILES / 'pieces/v360.mp4').read_bytes()), '/audio.mp4': ('audio/mp4', (FILES / 'pieces/a.mp4').read_bytes())}

class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/log': kind, body = 'text/plain', '\n'.join(LOG).encode()
        else:
            LOG.append(self.path); kind, body = SEND.get(self.path, ('text/plain', b''))
        self.send_response(200); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except OSError: pass
    def log_message(self, *_): pass

http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), Site).serve_forever()
