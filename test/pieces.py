"""Serves test/pieces.html and its media. Pages report to /say, and /log returns the reports. usage: pieces.py PORT"""
import json, os, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote

HERE, LOG = os.path.dirname(os.path.abspath(__file__)), []

class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def do_GET(self):
        path, kind, body = self.path.split("?")[0], "text/plain", b""
        if path == "/say": LOG.append(unquote(self.path[5:]))
        elif path == "/log": kind, body = "application/json", json.dumps(LOG).encode()
        elif path == "/": kind, body = "text/html", open(os.path.join(HERE, "pieces.html"), "rb").read()
        elif path.startswith("/pieces/"): body = open(os.path.join(HERE, "pieces", os.path.basename(path)), "rb").read()
        self.send_response(200)
        for k, v in [("Content-Type", kind), ("Content-Length", str(len(body)))]: self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, *a): pass

ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
