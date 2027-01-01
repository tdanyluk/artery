"""An article with an advert, menus and comments around it. The title says whether the advert shows and how the page is shown."""
import http.server, sys

TEXT = "The old harbour wakes before the town does. Ropes creak, gulls argue over the night's leftovers, and the first boat slips out while the street lamps are still on, as it has done for longer than anybody here remembers."
PAGE = f"""<!doctype html><html lang=en><title>...</title><meta name=author content="Ada Tester"><style>body {{ margin: 0; font: 15px sans-serif; background: #dde6ff }}
nav, aside {{ background: #335; color: #fff; padding: 20px }} aside {{ float: right; width: 260px; height: 900px }} #banner-ad {{ background: #f33; color: #fff; font-size: 40px; padding: 30px }}</style>
<nav><a href=/a>News</a> <a href=/b>Sport</a> <a href=/c>Weather</a></nav><div id=banner-ad>BUY THIS NOW</div><aside>Most read: nothing</aside>
<article><h1>The harbour at five in the morning</h1><p class=byline>By Ada Tester</p>{''.join(f'<p>{TEXT}</p>' + ('<h2>Later that day</h2>' if i == 3 else '') for i in range(12))}<script>document.title = 1</script></article>
<footer>Comments (0)</footer><script>
setInterval(() => document.title = (getComputedStyle(document.getElementById('banner-ad')).display === 'none' ? 'clean' : 'adverts') + (document.querySelector('artery-reader') ? ' reader' : ' page') + ' ' + Math.round(scrollY), 100)
</script>"""

class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = (PAGE if self.path == '/' else '<!doctype html><title>short</title><p>Nothing to read').encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.send_header('Content-Length', str(len(body))); self.end_headers()
        self.wfile.write(body)
    def log_message(self, *_): pass

http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), Site).serve_forever()
