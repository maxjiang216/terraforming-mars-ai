#!/usr/bin/env python3
"""Local page that advises during a solo game: python3 web/server.py [--net FILE] [--port 8765]
With --duel: during a two-player game (web/duel.html, src/duel_advisor.hpp, port 8767, flags in web/duel_flags.jsonl).
With --table: the same with 3 to 5 players (build/table, port 8768).

Serves web/index.html and web/app.js on this machine only, and passes each question to
`build/advise advise` (src/advisor.hpp). Advice you flag on the page goes to web/flags.jsonl.
"""
import argparse
import hashlib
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
DUEL_FILES = {'/': ('duel.html', 'text/html'), '/duel.js': ('duel.js', 'text/javascript')}


def newest_duel_net(name='duel'):
    """The last round of the training folder that was written to last: data/duel* for two players, data/table* for more."""
    nets = list((ROOT / 'data').glob(f'{name}*/w[0-9]*.bin'))
    if not nets:
        raise SystemExit(f'no net in data/{name}*; give one with --net')
    return max(nets, key=lambda p: p.stat().st_mtime)


def newest_net():
    """The last round of the first training folder that has any."""
    for folder in ('solo_night',):  # older folders have other inputs and do not load
        nets = list((ROOT / 'data' / folder).glob('w[0-9]*.bin'))
        if nets:
            return max(nets, key=lambda p: int(p.stem[1:]))
    raise SystemExit('no trained net in data/solo_night; give one with --net')


class Engine:
    """One search process; it is started again if it dies."""

    def __init__(self, net, duel=False, table=False):
        self.table, self.duel, self.net, self.lock, self.process, self.latest = table, duel, net, threading.Lock(), None, 0

    def ask(self, line):
        self.latest = mine = self.latest + 1
        with self.lock:
            if mine != self.latest:  # the page was reloaded or went on while this waited
                return json.dumps({'error': 'replaced by a newer question'})
            if self.process is None or self.process.poll() is not None:
                command = [ROOT / 'build/advise', 'advise', '--weights', self.net, '--missing', '0.2', '--vp', '1', '--spots', '1', '--threads', str(os.cpu_count())]
                if self.duel:  # nearly every turn in full, and more sets of cards played on than in training
                    command = [ROOT / ('build/table' if self.table else 'build/duel'), 'advise', '--weights', self.net, '--limit', '30000', '--sets', '16']
                self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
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
    return json.dumps({**info, 'cards': [pick(n) for n in info['cards']], 'corps': [pick(n) for n in info['corps']],
                       'board': info['board'], 'net': f'{engine.net.parent.name}/{engine.net.name}'})


def keep_game(events):
    """Saves the game on the page, one file per deal, for tools/duel_flag.py --live."""
    start = events.split(';')[:2]
    if len(start) < 2 or not start[1].startswith('mine'):
        return
    folder = ROOT / 'data/duel_live'
    folder.mkdir(parents=True, exist_ok=True)
    (folder / f"{hashlib.md5(';'.join(start).encode()).hexdigest()[:10]}.txt").write_text(events + '\n')


def make_handler(engine, port):
    cards, files, flags = card_info(engine), DUEL_FILES if engine.duel else FILES, 'web/duel_flags.jsonl' if engine.duel else 'web/flags.jsonl'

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
            if self.path in files:
                name, kind = files[self.path]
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
                answer = engine.ask(body)
                if engine.duel and '"error"' not in answer[:9]:
                    keep_game(body)
                self.reply(answer)
            elif self.path == '/flag':
                entry = {'time': time.strftime('%Y-%m-%d %H:%M:%S'), 'net': str(engine.net.relative_to(ROOT)), **json.loads(body)}
                with open(ROOT / flags, 'a') as f:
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
    ap.add_argument('--duel', action='store_true')
    ap.add_argument('--table', action='store_true')
    ap.add_argument('--port', type=int)
    args = ap.parse_args()
    args.port = args.port or (8768 if args.table else 8767 if args.duel else 8765)
    engine = Engine((args.net or (newest_duel_net('table') if args.table else newest_duel_net() if args.duel else newest_net())).resolve(), args.duel or args.table, args.table)
    server = ThreadingHTTPServer(('127.0.0.1', args.port), make_handler(engine, args.port))
    print(f'net {engine.net.relative_to(ROOT)}\nopen http://127.0.0.1:{args.port}', flush=True)
    server.serve_forever()


if __name__ == '__main__':
    main()
