"""Local-only preview. Uses the real C++ setup API with a simulated radio.

No host Wi-Fi, restart, or external account is changed. Preview settings are
temporary and removed when this process exits normally.
"""
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import argparse
import json
import subprocess
import tempfile
import threading
import time
import shutil

ROOT = Path(__file__).resolve().parents[1]


def serve(executable: Path, port: int, product='micro_360'):
    with tempfile.TemporaryDirectory(prefix='setup-preview-', dir=ROOT/'build/native') as folder:
        # Windows locks running executables; keep the normal test binary rebuildable.
        preview_executable = Path(folder)/executable.name
        shutil.copy2(executable, preview_executable)
        backend = subprocess.Popen([str(preview_executable), '--simulate', folder,product,str(ROOT/'web/airports.json.gz'),str(ROOT/'web/cities.json.gz')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8')
        qr = subprocess.check_output([str(preview_executable), '--qr'])
        lock = threading.Lock()
        started = time.monotonic()

        class Handler(BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *args):
                pass  # No passwords, request bodies, or Wi-Fi names in preview logs.

            def respond(self, status, body, mime='application/json', zipped=False):
                self.send_response(status)
                self.send_header('Content-Type', mime)
                self.send_header('Content-Length', str(len(body)))
                self.send_header('Cache-Control', 'no-store')
                self.send_header('Connection', 'close')
                if zipped:
                    self.send_header('Content-Encoding', 'gzip')
                self.end_headers()
                self.wfile.write(body)

            def api(self):
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if length < 0 or length > 4096:
                        return self.respond(400, b'{"error":"Request too large"}')
                    body = self.rfile.read(length).decode('utf-8')
                    headers = {key.lower(): value for key, value in self.headers.items()}
                    origin = headers.get('origin')
                    if origin == f'http://{headers.get("host")}':
                        headers['origin'] = 'http://planeslate.local'
                    headers['host'] = 'planeslate.local'
                    request = dict(method=self.command, path=self.path, body=body, headers=headers, now=int((time.monotonic()-started)*1000))
                    with lock:
                        backend.stdin.write(json.dumps(request)+'\n'); backend.stdin.flush()
                        reply = json.loads(backend.stdout.readline())
                    self.respond(reply['status'], reply['body'].encode('utf-8'))
                except (ValueError, BrokenPipeError):
                    self.respond(503, b'{"error":"Preview backend unavailable"}')

            def do_GET(self):
                if self.path.startswith('/api/'):
                    return self.api()
                if self.path == '/setup-qr.svg':
                    return self.respond(200, qr, 'image/svg+xml')
                assets = {'/': ('index.html.gz', 'text/html; charset=utf-8'), '/app.js': ('app.js.gz','text/javascript; charset=utf-8'),
                          '/health-ui.js': ('health-ui.js.gz','text/javascript; charset=utf-8'), '/place-search.js': ('place-search.js.gz','text/javascript; charset=utf-8'), '/timezone-lookup.js': ('timezone-lookup.js.gz','text/javascript; charset=utf-8'),
                          '/style.css': ('style.css.gz','text/css; charset=utf-8'), '/cities.json': ('cities.json.gz','application/json'), '/timezones.json': ('timezones.json.gz','application/json'), '/airports.json': ('airports.json.gz','application/json'), '/look-catalog.json': ('look-catalog.json.gz','application/json')}
                if self.path not in assets:
                    return self.respond(404,b'{}')
                name, mime = assets[self.path]
                self.respond(200,(ROOT/'web'/name).read_bytes(),mime,True)

            def do_POST(self):
                self.api()

        server = ThreadingHTTPServer(('127.0.0.1', port), Handler)
        print(f'Simulated setup preview: http://127.0.0.1:{port}/', flush=True)
        try:
            server.serve_forever()
        finally:
            server.server_close(); backend.terminate(); backend.wait(timeout=5)


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native',type=Path,required=True)
    parser.add_argument('--port',type=int,default=8765)
    parser.add_argument('--product',choices=['micro_360','mini_800','plus_1280'],default='micro_360')
    args=parser.parse_args()
    serve(args.native.resolve(),args.port,args.product)
