# MilkManCpp - console API tester
# Copyright (C) 2026 Peter Boos
# SPDX-License-Identifier: GPL-3.0-or-later

"""
MilkManCpp demo server - a tiny API to try MilkManCpp against, no real backend needed.

Needs only Python 3, no packages:
    python demo_server.py                      test server on port 8765
    python demo_server.py 8766 acceptance      a slightly different copy, to try --compare

Listens on http://localhost:8765 and offers:
    GET    /api/items              list of items (json)
    GET    /api/items/<id>         one item (xml)
    POST   /api/items              create an item, body = its name, answers 201 + xml + Location header
    PUT    /api/items/<id>         replace the name
    PATCH  /api/items/<id>         same as PUT
    DELETE /api/items/<id>         delete, answers 204
    HEAD   /api/items/<id>         headers only
    GET    /api/slow               answers after 300 ms
    POST   /api/login              body {"user": "...", "pass": "secret"} gives {"access_token": ...}
    GET    /api/whoami             needs header "Authorization: Bearer <token>", else 401
Everything is kept in memory, restart the server to start over.
Every item has a "modified" time that differs per server, handy to try compare "ignore" rules.
The acceptance variant calls item 2 "Tea pot (large)" and numbers new items from 500.
"""
import http.server
import json
import sys
import time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
VARIANT = sys.argv[2] if len(sys.argv) > 2 else "test"
TOKEN = "demo-token-123"
items = {"1": "Coffee mug", "2": "Tea pot (large)" if VARIANT == "acceptance" else "Tea pot"}
next_id = [500 if VARIANT == "acceptance" else 100]


def item_xml(item_id, name):
    return (f'<?xml version="1.0"?>\n<item id="{item_id}">\n'
            f'  <value code="id">{item_id}</value>\n'
            f'  <value code="name">{name}</value>\n'
            f'  <value code="modified">{time.strftime("%Y-%m-%dT%H:%M:%S")}.{int(time.time() * 1000) % 1000:03d}</value>\n'
            f'  <value code="tag">kitchen</value>\n'
            f'  <value code="tag">demo</value>\n'
            f'</item>').encode()


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    disable_nagle_algorithm = True  # otherwise every answer is ~40 ms late on keep-alive connections

    def log_message(self, fmt, *args):
        print(f"{self.command} {self.path}")

    def answer(self, code, body=b"", content_type="text/xml", extra=None):
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        for key, value in (extra or {}).items():
            self.send_header(key, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def request_body(self):
        length = int(self.headers.get("Content-Length", 0))
        return self.rfile.read(length).decode().strip()

    def route(self):
        path, method = self.path.split("?")[0], self.command

        if path == "/api/slow":
            time.sleep(0.3)
            return self.answer(200, b"<slow>done</slow>")

        if path == "/api/login" and method == "POST":
            try:
                login = json.loads(self.request_body())
            except ValueError:
                return self.answer(400, b'{"error": "body is not json"}', "application/json")
            if login.get("pass") != "secret":
                return self.answer(401, b'{"error": "wrong password"}', "application/json")
            answer = {"access_token": TOKEN, "user": login.get("user", ""), "expires_in": 3600}
            return self.answer(200, json.dumps(answer).encode(), "application/json")

        if path == "/api/whoami":
            if self.headers.get("Authorization") != f"Bearer {TOKEN}":
                return self.answer(401, b'{"error": "no valid token"}', "application/json")
            return self.answer(200, b'{"user": "tester", "role": "demo"}', "application/json")

        if path == "/api/items" and method == "GET":
            now = time.strftime("%Y-%m-%dT%H:%M:%S")
            data = [{"id": int(k), "name": v, "modified": now} for k, v in items.items()]
            return self.answer(200, json.dumps({"data": data, "total": len(data)}).encode(), "application/json")

        if path == "/api/items" and method == "POST":
            next_id[0] += 1
            item_id = str(next_id[0])
            items[item_id] = self.request_body()
            return self.answer(201, item_xml(item_id, items[item_id]), extra={"Location": f"/api/items/{item_id}"})

        if path.startswith("/api/items/"):
            item_id = path.rsplit("/", 1)[1]
            if item_id not in items:
                return self.answer(404, b"<error>item not found</error>")
            if method in ("GET", "HEAD"):
                return self.answer(200, item_xml(item_id, items[item_id]))
            if method in ("PUT", "PATCH"):
                items[item_id] = self.request_body()
                return self.answer(200, item_xml(item_id, items[item_id]))
            if method == "DELETE":
                del items[item_id]
                return self.answer(204)

        self.answer(404, b"<error>no such route</error>")

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = do_HEAD = route


if __name__ == "__main__":
    print(f"MilkManCpp demo server ({VARIANT}) on http://localhost:{PORT}  (Ctrl+C to stop)")
    http.server.ThreadingHTTPServer(("localhost", PORT), Handler).serve_forever()
