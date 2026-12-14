#!/usr/bin/env python3
"""Reads the plan limits with Claude Code's own /usage command and pushes them to the relay. Standard library only.

`claude -p /usage` runs the command locally (no model turn, nothing billed) and prints the same numbers as the
interactive /usage screen, per-model weekly limits included:

  Current session: 19% used · 1h 23m of 5h · resets Dec 14 at 11:19pm (Asia/Almaty)
  Current week (all models): 9% used · day 4 of 7 · resets Dec 18 at 12am (Asia/Almaty)
  Current week (Fable): 14% used · resets Dec 17 at 11:59pm (Asia/Almaty)

Run it where Claude Code is signed in to the account (the home server, from cron), so the gadget stays current
whichever computer or app the work happens in:

  usagepoll.py [--url http://127.0.0.1:8787] [--token T] [--every SECONDS] [-v]

URL and token default to $PHOSPHOR_URL / $PHOSPHOR_TOKEN, then ~/.claude/phosphor-usage.json (written by install.sh).
Without --every it polls once and exits (for cron).
"""
import argparse
import datetime as dt
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path
from zoneinfo import ZoneInfo

LINE = re.compile(r"^\s*Current (session|week(?: \(([^)]+)\))?)\s*:\s*<?\s*(\d+(?:\.\d+)?)\s*% used(.*)$", re.I)
# "resets Dec 18 at 12am (Asia/Almaty)" (2.1.336), "resets Dec 18, 12am (Asia/Almaty)" (2.1.346), "resets 9:05pm"
RESET = re.compile(r"resets\s+(?:([A-Z][a-z]{2})\s+(\d{1,2})(?:,|\s+at)?\s+)?(\d{1,2})(?::(\d{2}))?\s*([ap]m)\s*(?:\(([^)]+)\))?", re.I)
RESET_IN = re.compile(r"resets\s+in\s+(?:(\d+)\s*d)?\s*(?:(\d+)\s*h)?\s*(?:(\d+)\s*m)?", re.I)
MONTHS = {m: i + 1 for i, m in enumerate("jan feb mar apr may jun jul aug sep oct nov dec".split())}


def resets_at(text, now):
    """'resets Dec 18 at 12am (Asia/Almaty)' -> epoch seconds; 0 when there is no reset time (window not started)."""
    m = RESET.search(text)
    if not m:
        m = RESET_IN.search(text)
        if m and any(m.groups()):
            d, h, mi = (int(x or 0) for x in m.groups())
            return int(now + d * 86400 + h * 3600 + mi * 60)
        if "reset" in text.lower():
            print(f"usagepoll: cannot read the reset time in {text.strip()!r}", file=sys.stderr)
        return 0
    mon, day, hour, minute, ampm, tz = m.groups()
    try:
        zone = ZoneInfo(tz) if tz else None
    except Exception:
        zone = None
    local = dt.datetime.fromtimestamp(now, zone) if zone else dt.datetime.fromtimestamp(now).astimezone()
    zone = local.tzinfo
    h = int(hour) % 12 + (12 if ampm.lower() == "pm" else 0)
    mi = int(minute or 0)
    if mon:
        month = MONTHS.get(mon.lower())
        if not month:
            return 0
        best = None
        for year in (local.year - 1, local.year, local.year + 1):  # the one nearest to now (December -> January)
            try:
                t = dt.datetime(year, month, int(day), h, mi, tzinfo=zone)
            except ValueError:
                continue
            if best is None or abs(t.timestamp() - now) < abs(best.timestamp() - now):
                best = t
        return int(best.timestamp()) if best else 0
    t = local.replace(hour=h, minute=mi, second=0, microsecond=0)  # time only: the next one
    if t.timestamp() <= now:
        t += dt.timedelta(days=1)
    return int(t.timestamp())


def parse(text, now=None):
    now = now or time.time()
    out = {}
    for line in text.splitlines():
        m = LINE.match(line)
        if not m:
            continue
        what, model, pct, rest = m.groups()
        if what.lower() == "session":
            key = "five_hour"
        elif not model or model.lower() in ("all models", "all"):
            key = "seven_day"
        else:
            key = "seven_day_" + re.sub(r"[^a-z0-9]+", "_", model.lower()).strip("_")[:20]
        out[key] = {"used_percentage": float(pct), "resets_at": resets_at(rest, now)}
    return out


def claude_bin():
    found = os.environ.get("CLAUDE_BIN") or shutil.which("claude")
    if found:
        return found
    for p in ("~/.local/bin/claude", "~/.claude/local/claude", "/usr/local/bin/claude"):
        p = os.path.expanduser(p)
        if os.access(p, os.X_OK):
            return p
    sys.exit("usagepoll: claude not found (set CLAUDE_BIN)")


def read_usage(exe):
    with tempfile.TemporaryDirectory(prefix="phosphor-usage-") as cwd:
        r = subprocess.run([exe, "-p", "/usage", "--output-format", "json", "--no-session-persistence"],
                           cwd=cwd, capture_output=True, text=True, timeout=90, stdin=subprocess.DEVNULL)
    try:
        d = json.loads(r.stdout)
    except ValueError:
        raise RuntimeError(f"claude exited {r.returncode}: {(r.stderr or r.stdout).strip()[:300]}")
    if d.get("is_error"):
        raise RuntimeError("claude: " + str(d.get("result"))[:300])
    return d.get("result") or ""


def push(url, token, windows):
    body = json.dumps({"rate_limits": windows, "source": socket.gethostname().split(".")[0][:24] + " /usage"}).encode()
    req = urllib.request.Request(url.rstrip("/") + "/push", data=body, method="POST",
                                 headers={"Content-Type": "application/json", "X-Token": token or ""})
    with urllib.request.urlopen(req, timeout=10) as r:
        return r.status


def config(args):
    cfg = {}
    try:
        cfg = json.loads((Path.home() / ".claude" / "phosphor-usage.json").read_text())
    except (OSError, ValueError):
        pass
    url = args.url or os.environ.get("PHOSPHOR_URL") or cfg.get("url")
    token = args.token or os.environ.get("PHOSPHOR_TOKEN") or cfg.get("token", "")
    if not url:
        sys.exit("usagepoll: no relay url (--url, $PHOSPHOR_URL or ~/.claude/phosphor-usage.json)")
    return url, token


def once(exe, url, token, verbose):
    text = read_usage(exe)
    windows = parse(text)
    if verbose:
        print(text, file=sys.stderr)
        print(json.dumps(windows), file=sys.stderr)
    if not windows:
        first = text.strip().splitlines()[:1]
        raise RuntimeError("no limits in /usage output (signed in with a Pro/Max account?): " + (first[0] if first else "empty"))
    push(url, token, windows)
    return windows


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--url")
    ap.add_argument("--token")
    ap.add_argument("--every", type=int, default=0, help="poll forever, this many seconds apart")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()
    url, token = config(args)
    exe = claude_bin()
    while True:
        try:
            w = once(exe, url, token, args.verbose)
            if args.verbose or args.every:
                print(time.strftime("%H:%M:%S"), " ".join(f"{k}={v['used_percentage']:g}%" for k, v in w.items()), flush=True)
        except Exception as e:  # keep polling through a network blip or an expired sign-in
            print(f"usagepoll: {e}", file=sys.stderr, flush=True)
            if not args.every:
                sys.exit(1)
        if not args.every:
            return
        time.sleep(max(30, args.every))


if __name__ == "__main__":
    main()
