#!/usr/bin/env python3
"""Browser front end of the interactive simulator. Standard library only; listens on 127.0.0.1 only.
SPDX-License-Identifier: GPL-3.0-or-later

    server.py SIM_BINARY ROUTE.ovroute [PORT]
"""
import json
import os
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

FRAME = 240 * 320 * 2
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(REPO, "tools"))
import ovconfig_check  # noqa: E402
MAX_PAGES = 10
ARGS = {"s": 2, "p": 3, "k": 1, "n": 1, "z": 1, "t": 1, "h": 1, "w": 1, "r": 0, "g": 1}     # command -> number of integer arguments


class Sim:
    def __init__(self, binary, route, screens=os.path.join(HERE, "screens")):
        self.cmd = [binary, route, screens]
        self.screens = screens
        self.lock = threading.Lock()
        self.proc = subprocess.Popen(self.cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def step(self, events):
        """Send validated commands, return (screen name, frame bytes)."""
        lines = []
        for ev in events:
            name, args = ev[0], ev[1:]
            if ARGS.get(name) != len(args) or not all(type(a) is int and -10000 <= a <= 10000 for a in args):
                raise ValueError("bad command")
            lines.append(" ".join([name] + [str(a) for a in args]))
        with self.lock:
            self.proc.stdin.write(("\n".join(lines + ["f"]) + "\n").encode("ascii"))
            self.proc.stdin.flush()
            screen = self.proc.stdout.readline().decode("ascii").strip()
            frame = self.proc.stdout.read(FRAME)
        if len(frame) != FRAME:
            raise OSError("simulator process stopped")
        return screen, frame

    def page_path(self, number):
        return os.path.join(self.screens, "page%d.json" % number)

    def pages(self):
        found = []
        for number in range(1, MAX_PAGES + 1):
            if not os.path.exists(self.page_path(number)):
                break
            found.append(ovconfig_check.ovschema.load_json(self.page_path(number)))
        return found

    def save_pages(self, pages, show):
        """Check every page, write page1.json..pageN.json, remove the higher ones, reload the simulator."""
        problems = check_pages(pages)
        if problems or type(show) is not int:
            raise ValueError("; ".join(problems) or "bad page number")
        with self.lock:
            for number, doc in enumerate(pages, 1):
                with open(self.page_path(number) + ".tmp", "w", encoding="utf-8") as out:
                    json.dump(doc, out, indent=1)
                os.replace(self.page_path(number) + ".tmp", self.page_path(number))
            for number in range(len(pages) + 1, MAX_PAGES + 1):
                if os.path.exists(self.page_path(number)):
                    os.remove(self.page_path(number))
        self.step([["r"], ["g", show]])

    def close(self):
        self.proc.stdin.close()
        self.proc.wait(timeout=5)
        self.proc.stdout.close()


def sources():
    table = ovconfig_check.ovschema.load_json(os.path.join(REPO, "generated", "datasources.json"))
    return {s["id"]: s for s in table["sources"]}


def check_pages(pages):
    if not isinstance(pages, list) or not 1 <= len(pages) <= MAX_PAGES:
        return ["servono da 1 a %d pagine" % MAX_PAGES]
    caps = ovconfig_check.ovschema.load_json(os.path.join(REPO, "generated", "caps.json"))
    schema = ovconfig_check.ovschema.load_json(os.path.join(REPO, "schemas", "screen", "screen.v1.schema.json"))
    known, problems = sources(), []
    for number, doc in enumerate(pages, 1):
        label = "page%d" % number
        errors = ovconfig_check.ovschema.validate(schema, doc)
        problems.extend("%s: %s" % (label, e) for e in errors)
        if not errors:
            ovconfig_check.check_elements(doc["widgets"], doc["grid"], known, set(caps["widgets"]["types"]),
                                          caps["limits"], label, problems)
            if sum(w["type"] == "map" for w in doc["widgets"]) > 1:
                problems.append("%s: una sola mappa per pagina" % label)
    return problems


def make_server(sim, port):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def reply(self, code, kind, body, screen=None):
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            if screen:
                self.send_header("X-Screen", screen)
            self.end_headers()
            self.wfile.write(body)

        def local(self):                          # refuse DNS-rebinding requests
            port_now = self.server.server_address[1]
            return self.headers.get("Host") in ("127.0.0.1:%d" % port_now, "localhost:%d" % port_now)

        def do_GET(self):
            if self.local() and self.path == "/screens":
                body = {"pages": sim.pages(),
                        "sources": [k for k, s in sources().items() if s["type"] == "number"]}
                return self.reply(200, "application/json", json.dumps(body).encode())
            if not self.local() or self.path != "/":
                return self.reply(404, "text/plain", b"not found")
            with open(os.path.join(HERE, "index.html"), "rb") as f:
                return self.reply(200, "text/html; charset=utf-8", f.read())

        def do_POST(self):
            # a JSON content type cannot be sent cross-origin without a preflight, which is never granted
            if not self.local() or self.path not in ("/step", "/screens") or self.headers.get("Content-Type") != "application/json":
                return self.reply(404, "text/plain", b"not found")
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= 16384:
                    raise ValueError("bad length")
                body = json.loads(self.rfile.read(length))
                if self.path == "/screens":
                    sim.save_pages(body["pages"], body["show"])
                    return self.reply(200, "text/plain", b"ok")
                screen, frame = sim.step(body)
            except (ValueError, TypeError, IndexError, KeyError):
                return self.reply(400, "text/plain", b"bad request")
            except OSError:
                return self.reply(500, "text/plain", b"simulator stopped")
            return self.reply(200, "application/octet-stream", frame, screen)

    return ThreadingHTTPServer(("127.0.0.1", port), Handler)


def main(argv):
    if len(argv) not in (3, 4):
        print(__doc__, file=sys.stderr)
        return 2
    sim = Sim(argv[1], argv[2])
    server = make_server(sim, int(argv[3]) if len(argv) == 4 else 8700)
    print("anteprima: http://127.0.0.1:%d/   (Ctrl+C per uscire)" % server.server_address[1], flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        sim.close()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
