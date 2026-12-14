#!/usr/bin/env python3
"""Relay for Claude plan limits, for the Phosphor gadget's Claude page. Standard library only.

Claude Code hands its status line command the plan's 5-hour and 7-day limits (claude.ai Pro/Max subscribers,
https://code.claude.com/docs/en/statusline, `rate_limits.five_hour` / `.seven_day`: used_percentage, resets_at).
statusline.py, installed on each computer by install.sh, POSTs them here after every answer that changes them.
usagepoll.py, run from cron where Claude Code is signed in (this server), reads Claude Code's own `/usage` command
every couple of minutes and POSTs the same two plus the per-model weekly limits (seven_day_fable, ...). The gadget
reads the latest of either.

  GET  /usage        the windows, freshness and source (see README)
  POST /push         {"rate_limits": {"five_hour": {...}, "seven_day_fable": {...}}, "source": "MacBookAir"},
                     header X-Token: $PUSH_TOKEN (when set)
  GET  /install.sh   hooks a computer up: curl -fsS http://<this>/install.sh | sh -s <token>
  GET  /statusline.py, GET /  (a small status page)
"""
import json
import os
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PORT = int(os.environ.get("PORT", "8787"))
TOKEN = os.environ.get("PUSH_TOKEN", "")
DATA = Path(os.environ.get("DATA_FILE", "/data/usage.json"))
HERE = Path(__file__).resolve().parent
PUSHED = ("five_hour", "seven_day")  # the first two, in this order; per-model weeks (seven_day_<model>) follow
KEY = re.compile(r"^(five_hour|seven_day(_[a-z0-9_]{1,20})?)$")
LENGTH = {"five_hour": 5 * 3600}  # every other window is a week
MAX_WINDOWS = 4  # what the gadget draws

lock = threading.Lock()
# {"push": {"windows": {"five_hour": {...}, "seven_day": {...}}, "at": epoch, "source": str}}
state = {"push": {"windows": {}, "at": 0, "source": ""}}
try:
    saved = json.loads(DATA.read_text())
    if "push" in saved:
        state["push"] = saved["push"]
    elif "updated_at" in saved:  # the first version kept the pushed windows at the top
        state["push"] = {"windows": {k: saved[k] for k in PUSHED if saved.get(k)}, "at": saved["updated_at"],
                         "source": saved.get("source", "")}
except (OSError, ValueError):
    pass


def save():
    try:
        DATA.parent.mkdir(parents=True, exist_ok=True)
        tmp = DATA.with_suffix(".tmp")
        tmp.write_text(json.dumps(state))
        tmp.replace(DATA)
    except OSError:
        pass  # no volume: the numbers live in memory


def window(pct, at):
    try:
        return {"used_percentage": max(0.0, min(float(pct), 1000.0)), "resets_at": int(at)}
    except (TypeError, ValueError):
        return None


# ---------------------------------------------------------------------------------------------------------------------
# The view
# ---------------------------------------------------------------------------------------------------------------------

def snapshot():
    now = int(time.time())
    with lock:
        push = json.loads(json.dumps(state["push"]))
    windows = []
    keys = [k for k in PUSHED if k in push["windows"]] + sorted(k for k in push["windows"] if k not in PUSHED)
    for key in keys[:MAX_WINDOWS]:
        w = push["windows"][key]
        reset = w["resets_at"]
        pct = w["used_percentage"]
        if reset and reset <= now:  # the window has reset since: nothing used in the new one yet
            reset, pct = 0, 0.0
        windows.append({"key": key, "label": "session" if key == "five_hour" else "week" if key == "seven_day"
                        else key.replace("seven_day_", "").replace("_", " "),
                        "used_percentage": pct, "resets_at": reset, "length_s": LENGTH.get(key, 7 * 86400)})
    out = {"now": now, "updated_at": push["at"], "source": push["source"], "windows": windows}
    for w in windows:  # the first version's fields, for older firmware
        if w["key"] in PUSHED:
            out[w["key"]] = {"used_percentage": w["used_percentage"], "resets_at": w["resets_at"]}
    return out


class Handler(BaseHTTPRequestHandler):
    server_version = "claude-usage/4"

    def send(self, code, body=b"", ctype="application/json"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def base_url(self):
        return "http://" + (self.headers.get("Host") or f"localhost:{PORT}")

    def do_GET(self):
        path = self.path.split("?")[0]
        if path == "/usage":
            self.send(200, json.dumps(snapshot()).encode())
        elif path == "/statusline.py":
            self.send(200, (HERE / "statusline.py").read_bytes(), "text/x-python; charset=utf-8")
        elif path == "/install.sh":
            script = (HERE / "install.sh").read_text().replace("@URL@", self.base_url())
            self.send(200, script.encode(), "text/x-shellscript; charset=utf-8")
        elif path == "/":
            s = snapshot()
            rows = "".join(f"<p>{w['label']}: <b>{w['used_percentage']:.0f}%</b></p>" for w in s["windows"]) or "<p>no data</p>"
            age = f"{s['now'] - s['updated_at']} s ago from {s['source']}" if s["updated_at"] else "never"
            html = (f"<!doctype html><meta charset=utf-8><title>Claude usage</title><body style='font:18px sans-serif'>"
                    f"<h1>Claude plan limits</h1>{rows}<p>Updated {age}.</p>"
                    f"<p>Hook up a computer: <code>curl -fsS {self.base_url()}/install.sh | sh -s TOKEN</code></p>")
            self.send(200, html.encode(), "text/html; charset=utf-8")
        else:
            self.send(404, b'{"error":"not found"}')

    def do_POST(self):
        if self.path.split("?")[0] != "/push":
            return self.send(404, b'{"error":"not found"}')
        if TOKEN and self.headers.get("X-Token") != TOKEN:
            return self.send(401, b'{"error":"token"}')
        try:
            n = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(min(n, 65536)) or b"{}")
        except ValueError:
            return self.send(400, b'{"error":"json"}')
        rl = body.get("rate_limits") or {}
        got = {}
        for k, v in list(rl.items())[:8] if isinstance(rl, dict) else []:
            if KEY.match(str(k)) and isinstance(v, dict):
                w = window(v.get("used_percentage"), v.get("resets_at"))
                if w:
                    got[k] = w
        if not got:
            return self.send(400, b'{"error":"no rate_limits windows"}')
        with lock:
            state["push"]["windows"].update(got)
            state["push"]["at"] = int(time.time())
            state["push"]["source"] = str(body.get("source", ""))[:40]
            save()
        self.send(204)

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    print(f"claude-usage on :{PORT}; push token {'set' if TOKEN else 'NOT set: anyone on the network can push'}", flush=True)
    ThreadingHTTPServer(("", PORT), Handler).serve_forever()
