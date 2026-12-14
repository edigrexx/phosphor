#!/usr/bin/env python3
"""Relay for Claude plan limits, for the Phosphor gadget's Claude page. Standard library only.

Two sources, merged:

* Pushes (official). Claude Code hands its status line command the plan's 5-hour and 7-day limits
  (https://code.claude.com/docs/en/statusline, `rate_limits.five_hour` / `.seven_day`: used_percentage, resets_at).
  statusline.py, installed on each computer by install.sh, POSTs them here after every answer that changes them.
* Polling (optional, unofficial). With CLAUDE_CODE_OAUTH_TOKEN set (from `claude setup-token`), the relay reads the
  account's usage every POLL_SECONDS from the endpoint Claude Code's /usage screen uses. That also has the per-model
  weekly limits (Fable, ...) and the extra usage. The endpoint is not documented and may change; if it stops
  answering, the pushes still work.

  GET  /usage        merged windows, extra usage, freshness (see README)
  GET  /debug        the last polled answer, as received (usage numbers only)
  POST /push         {"rate_limits": {...}, "source": "MacBookAir"}, header X-Token: $PUSH_TOKEN (when set)
  GET  /install.sh   hooks a computer up: curl -fsS http://<this>/install.sh | sh -s <token>
  GET  /statusline.py, GET /  (a small status page)
"""
import json
import os
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PORT = int(os.environ.get("PORT", "8787"))
TOKEN = os.environ.get("PUSH_TOKEN", "")
OAUTH = os.environ.get("CLAUDE_CODE_OAUTH_TOKEN", "").strip()
POLL_S = max(60, int(os.environ.get("POLL_SECONDS", "90")))
USAGE_URL = os.environ.get("USAGE_URL", "https://api.anthropic.com/api/oauth/usage")
DATA = Path(os.environ.get("DATA_FILE", "/data/usage.json"))
HERE = Path(__file__).resolve().parent
PUSHED = ("five_hour", "seven_day")
LENGTH = {"five_hour": 5 * 3600}  # every other window is a week

lock = threading.Lock()
# {"push": {"windows": {...}, "at": epoch, "source": str}, "poll": {"windows": {...}, "extra": {...}|None, "at": epoch}}
state = {"push": {"windows": {}, "at": 0, "source": ""}, "poll": {"windows": {}, "extra": None, "at": 0}}
poll_status = {"ok": False, "at": 0, "error": "no token" if not OAUTH else "not yet"}
last_poll_raw = {}
try:
    saved = json.loads(DATA.read_text())
    if "push" in saved:
        state.update(saved)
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


def epoch(iso):
    if not iso:
        return 0
    try:
        return int(datetime.fromisoformat(str(iso).replace("Z", "+00:00")).timestamp())
    except ValueError:
        return 0


# ---------------------------------------------------------------------------------------------------------------------
# Polling
# ---------------------------------------------------------------------------------------------------------------------

def poll_once():
    global last_poll_raw
    req = urllib.request.Request(USAGE_URL, headers={
        "Authorization": f"Bearer {OAUTH}", "anthropic-beta": "oauth-2025-04-20",
        "Accept": "application/json", "User-Agent": "claude-usage-relay/1"})
    with urllib.request.urlopen(req, timeout=20) as r:
        data = json.load(r)
    windows, extra = {}, None
    for key, v in data.items():
        if not isinstance(v, dict):
            continue
        if "utilization" in v and key != "extra_usage":
            if v.get("utilization") is None and not v.get("resets_at"):
                continue  # a window the plan does not have
            w = window(v.get("utilization") or 0, epoch(v.get("resets_at")))
            if w:
                windows[key] = w
        elif key == "extra_usage":
            extra = v
    with lock:
        last_poll_raw = data
        state["poll"] = {"windows": windows, "extra": extra, "at": int(time.time())}
        save()


def poller():
    while True:
        wait = POLL_S
        try:
            poll_once()
            poll_status.update(ok=True, at=int(time.time()), error="")
        except urllib.error.HTTPError as e:
            poll_status.update(ok=False, at=int(time.time()), error=f"HTTP {e.code}")
            if e.code == 429:
                wait = max(POLL_S, int(e.headers.get("Retry-After") or 0), 300)
        except Exception as e:  # noqa: BLE001 - keep polling whatever went wrong
            poll_status.update(ok=False, at=int(time.time()), error=type(e).__name__)
        time.sleep(wait)


# ---------------------------------------------------------------------------------------------------------------------
# The merged view
# ---------------------------------------------------------------------------------------------------------------------

def snapshot():
    now = int(time.time())
    with lock:
        push, poll = json.loads(json.dumps(state["push"])), json.loads(json.dumps(state["poll"]))
    merged = {}
    for key, w in poll["windows"].items():
        merged[key] = (w, poll["at"], "server")
    for key, w in push["windows"].items():  # a push is fresher when it came after the last poll
        if key not in merged or push["at"] >= poll["at"]:
            merged[key] = (w, push["at"], push["source"])
    order = sorted(merged, key=lambda k: (k != "five_hour", k != "seven_day", -merged[k][0]["used_percentage"], k))
    windows = []
    for key in order:
        w, at, _ = merged[key]
        reset = w["resets_at"]
        pct = w["used_percentage"]
        if reset and reset <= now:  # the window has reset since: nothing used in the new one yet
            reset, pct = 0, 0.0
        windows.append({"key": key, "label": "session" if key == "five_hour" else "week" if key == "seven_day"
                        else key.replace("seven_day_", "").replace("_", " "),
                        "used_percentage": pct, "resets_at": reset, "length_s": LENGTH.get(key, 7 * 86400)})
    updated = max(push["at"], poll["at"])
    out = {"now": now, "updated_at": updated, "source": push["source"] if push["at"] >= poll["at"] else "server",
           "windows": windows, "extra": None,
           "poll": {"enabled": bool(OAUTH), **poll_status}}
    ex = poll.get("extra")
    if isinstance(ex, dict):
        out["extra"] = {"enabled": bool(ex.get("is_enabled")), "used": ex.get("used_credits"),
                        "limit": ex.get("monthly_limit"), "utilization": ex.get("utilization")}
    for w in windows:  # the first version's fields, for older firmware
        if w["key"] in PUSHED:
            out[w["key"]] = {"used_percentage": w["used_percentage"], "resets_at": w["resets_at"]}
    return out


class Handler(BaseHTTPRequestHandler):
    server_version = "claude-usage/2"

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
        elif path == "/debug":
            with lock:
                raw = dict(last_poll_raw)
            self.send(200, json.dumps({"poll": poll_status, "raw": raw}, indent=1).encode())
        elif path == "/statusline.py":
            self.send(200, (HERE / "statusline.py").read_bytes(), "text/x-python; charset=utf-8")
        elif path == "/install.sh":
            script = (HERE / "install.sh").read_text().replace("@URL@", self.base_url())
            self.send(200, script.encode(), "text/x-shellscript; charset=utf-8")
        elif path == "/":
            s = snapshot()
            rows = "".join(f"<p>{w['label']}: <b>{w['used_percentage']:.0f}%</b></p>" for w in s["windows"]) or "<p>no data</p>"
            age = f"{s['now'] - s['updated_at']} s ago from {s['source']}" if s["updated_at"] else "never"
            poll = s["poll"]
            ptxt = "off (no CLAUDE_CODE_OAUTH_TOKEN)" if not poll["enabled"] else "ok" if poll["ok"] else poll["error"]
            html = (f"<!doctype html><meta charset=utf-8><title>Claude usage</title><body style='font:18px sans-serif'>"
                    f"<h1>Claude plan limits</h1>{rows}<p>Updated {age}. Polling: {ptxt}.</p>"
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
        for k in PUSHED:
            v = rl.get(k)
            if isinstance(v, dict):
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
    print(f"claude-usage on :{PORT}; push token {'set' if TOKEN else 'NOT set'}; "
          f"polling {'every %d s' % POLL_S if OAUTH else 'off (no CLAUDE_CODE_OAUTH_TOKEN)'}", flush=True)
    if OAUTH:
        threading.Thread(target=poller, daemon=True).start()
    ThreadingHTTPServer(("", PORT), Handler).serve_forever()
