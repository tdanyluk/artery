"""A page whose title is what the browser said it is: in the request, in the hints beside it, and to scripts."""
import http.server, sys

PAGE = """<!doctype html><title>...</title><body style="background:#cfc"><script>
const own = navigator.userAgentData?.brands.map(b => b.brand + b.version).join() ?? '', sent = %r;
document.title = [/(?:Chrome|Firefox)\\/\\d+/.exec(sent[0]) ?? 'own', sent[0] === navigator.userAgent ? 'same' : 'differs', navigator.platform,
  / blood-browser\\/\\S+ Artery\\/\\S+$/.test(sent[0]) ? 'artery' : / blood-browser\\/\\S+$/.test(sent[0]) ? 'engine' : 'plain',
  !sent[1] && !('userAgentData' in navigator) ? 'bare' :
  sent[1].replace(/[";v= ]/g, '').includes(own.replace(/[;v= ]/g, '')) && own.includes('Google Chrome') ? 'hints' : 'no hints'].join(' ');
</script>"""

class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = (PAGE % [self.headers.get('User-Agent', ''), self.headers.get('Sec-CH-UA', '')]).encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        self.wfile.write(body)
    def log_message(self, *_): pass

http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), Site).serve_forever()
