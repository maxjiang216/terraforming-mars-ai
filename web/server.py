#!/usr/bin/env python3
"""Local page that advises during a solo game: python3 web/server.py [--net FILE] [--port 8765]

Serves web/index.html and web/app.js on this machine only, and passes each question to
`build/advise advise` (src/solo/advisor.hpp). Advice you flag on the page goes to web/flags.jsonl.
"""
import argparse
import json
import os
import re
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FILES = {'/': ('index.html', 'text/html'), '/app.js': ('app.js', 'text/javascript')}


def newest_net():
    """The last round of the first training folder that has any."""
    for folder in ('solo_night',):  # older folders have other inputs and do not load
        nets = list((ROOT / 'data' / folder).glob('w[0-9]*.bin'))
        if nets:
            return max(nets, key=lambda p: int(p.stem[1:]))
    raise SystemExit('no trained net in data/solo_night; give one with --net')


class Engine:
    """One search process; it is started again if it dies."""

    def __init__(self, net):
        self.net, self.lock, self.process, self.latest = net, threading.Lock(), None, 0

    def ask(self, line):
        self.latest = mine = self.latest + 1
        with self.lock:
            if mine != self.latest:  # the page was reloaded or went on while this waited
                return json.dumps({'error': 'replaced by a newer question'})
            if self.process is None or self.process.poll() is not None:
                self.process = subprocess.Popen([ROOT / 'build/advise', 'advise', '--weights', self.net, '--missing', '0.2', '--vp', '1', '--spots', '1',
                                                 '--threads', str(os.cpu_count())],
                                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
            try:
                self.process.stdin.write(line + '\n')
                self.process.stdin.flush()
                answer = self.process.stdout.readline()
            except BrokenPipeError:
                answer = ''
            return answer.strip() or json.dumps({'error': 'the search stopped; undo the last step and try again'})


def card_info(engine):
    info = json.loads(engine.ask('cards'))
    known = {c['name']: c for c in json.loads(re.search(r'const CARDS = (\[.*?\]);\n', (ROOT / 'cards/cards.html').read_text(), re.S).group(1))}
    pick = lambda name: {'name': name, **{k: known[name][k] for k in ('cost', 'type', 'tags', 'text')}}
    return json.dumps({'cards': [pick(n) for n in info['cards']], 'corps': [pick(n) for n in info['corps']],
                       'board': info['board'], 'net': f'{engine.net.parent.name}/{engine.net.name}'})


def make_handler(engine, port):
    cards = card_info(engine)

    class Handler(BaseHTTPRequestHandler):
        def reply(self, body, kind='application/json', code=200):
            data = body.encode()
            self.send_response(code)
            self.send_header('Content-Type', kind + '; charset=utf-8')
            self.send_header('Content-Length', str(len(data)))
            self.send_header('Cache-Control', 'no-store')
            try:
                self.end_headers()
                self.wfile.write(data)
            except (BrokenPipeError, ConnectionResetError):  # the page was reloaded meanwhile
                pass

        def local(self):  # other web sites must not reach this through the browser
            if self.headers.get('Host') in (f'127.0.0.1:{port}', f'localhost:{port}'):
                return True
            self.reply('{"error":"local only"}', code=403)
            return False

        def do_GET(self):
            if not self.local():
                return
            if self.path in FILES:
                name, kind = FILES[self.path]
                self.reply((ROOT / 'web' / name).read_text(), kind)
            elif self.path == '/cards':
                self.reply(cards)
            else:
                self.reply('{"error":"not found"}', code=404)

        def do_POST(self):
            if not self.local():
                return
            size = int(self.headers.get('Content-Length', 0))
            if size > 60000:
                return self.reply('{"error":"too long"}', code=413)
            body = self.rfile.read(size).decode()
            if self.path == '/ask':
                if not re.fullmatch(r'[a-z0-9 ;_-]*', body):
                    return self.reply('{"error":"bad question"}', code=400)
                self.reply(engine.ask(body))
            elif self.path == '/flag':
                entry = {'time': time.strftime('%Y-%m-%d %H:%M:%S'), 'net': str(engine.net.relative_to(ROOT)), **json.loads(body)}
                with open(ROOT / 'web/flags.jsonl', 'a') as f:
                    f.write(json.dumps(entry, ensure_ascii=False) + '\n')
                self.reply('{"ok":true}')
            else:
                self.reply('{"error":"not found"}', code=404)

        def log_message(self, *args):
            pass

    return Handler


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--net', type=Path)
    ap.add_argument('--port', type=int, default=8765)
    args = ap.parse_args()
    engine = Engine((args.net or newest_net()).resolve())
    server = ThreadingHTTPServer(('127.0.0.1', args.port), make_handler(engine, args.port))
    print(f'net {engine.net.relative_to(ROOT)}\nopen http://127.0.0.1:{args.port}', flush=True)
    server.serve_forever()


if __name__ == '__main__':
    main()
