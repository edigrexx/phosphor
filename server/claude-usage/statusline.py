#!/usr/bin/env python3
"""Claude Code status line: the model and the plan's limits, e.g. "Opus 5.5 · 5h 29% · 7d 4%". When the limits change
it also sends them to the claude-usage relay (config in ~/.claude/phosphor-usage.json: {"url", "token"}), from a
detached process so the status line never waits for the network. Installed by install.sh."""
import json
import os
import socket
import subprocess
import sys
import time
import urllib.request

HOME = os.path.expanduser("~/.claude")
CONF = os.path.join(HOME, "phosphor-usage.json")
LAST = os.path.join(HOME, ".phosphor-usage-last")
RESEND_S = 600  # unchanged limits go out again after this long, so a restarted relay fills up


def push(payload):
    try:
        with open(CONF) as f:
            conf = json.load(f)
        req = urllib.request.Request(conf["url"].rstrip("/") + "/push", data=payload.encode(), method="POST",
                                     headers={"Content-Type": "application/json", "X-Token": conf.get("token", "")})
        urllib.request.urlopen(req, timeout=4).read()
    except Exception:  # noqa: BLE001 - the status line must never fail because the relay is away
        pass


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--push":
        return push(sys.argv[2])
    try:
        data = json.load(sys.stdin)
    except ValueError:
        data = {}
    rl = data.get("rate_limits") or {}
    parts = [(data.get("model") or {}).get("display_name", "")]
    for key, name in (("five_hour", "5h"), ("seven_day", "7d")):
        w = rl.get(key)
        if isinstance(w, dict) and w.get("used_percentage") is not None:
            parts.append(f"{name} {round(w['used_percentage'])}%")
    print(" · ".join(p for p in parts if p))

    windows = {k: rl[k] for k in ("five_hour", "seven_day") if isinstance(rl.get(k), dict)}
    if not windows or not os.path.exists(CONF):
        return
    sig = json.dumps(windows, sort_keys=True)
    try:
        with open(LAST) as f:
            last = f.read()
        at = os.path.getmtime(LAST)
    except OSError:
        last, at = "", 0
    if sig == last and time.time() - at < RESEND_S:
        return
    with open(LAST, "w") as f:
        f.write(sig)
    payload = json.dumps({"rate_limits": windows, "source": socket.gethostname().split(".")[0]})
    subprocess.Popen([sys.executable, os.path.abspath(__file__), "--push", payload], start_new_session=True,
                     stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == "__main__":
    main()
