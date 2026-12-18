"""Serves the audio review page and saves what is submitted to review.json beside it.
Run from the repo root: python Analysis/AudioReview/serve.py  (port 5183)"""
import http.server
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))


class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=HERE, **k)

    def do_POST(self):
        if self.path != '/submit':
            self.send_error(404)
            return
        n = int(self.headers.get('Content-Length', 0))
        if n > 1_000_000:
            self.send_error(413)
            return
        try:
            data = json.loads(self.rfile.read(n))
        except ValueError:
            self.send_error(400)
            return
        with open(os.path.join(HERE, 'review.json'), 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=1)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'saved')


http.server.ThreadingHTTPServer(('127.0.0.1', 5183), H).serve_forever()
