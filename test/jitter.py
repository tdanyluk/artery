"""A long dark page that was white at first, as pages are that load late. usage: jitter.py port"""
import http.server, sys

PAGE = """<!doctype html><title>...</title><style>body { margin: 0; background: #fff } .on { background: #143 } p { margin: 0; height: 60px; color: #7c9; font: 20px sans-serif }</style><body>""" + "".join(
    f"<p>Line {i}</p>" for i in range(400)) + """<script>setTimeout(() => { document.body.className = 'on'; document.title = 'dark' }, 7000)
// Real pages need a while for each turn of the wheel.
let turns = 0; addEventListener('scroll', () => { document.title = `dark, ${++turns} turns, at ${Math.round(scrollY)}`; const end = performance.now() + 60; while (performance.now() < end); })</script>"""

class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = PAGE.encode(); self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def log_message(self, *_): pass

http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), Site).serve_forever()
