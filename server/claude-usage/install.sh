#!/bin/sh
# Hooks this computer's Claude Code up to the claude-usage relay at @URL@: a status line that shows the plan limits
# ("Opus 5.5 · 5h 29% · 7d 4%") and sends them to the relay whenever they change.
#
#   curl -fsS @URL@/install.sh | sh -s <token>
#
# Writes ~/.claude/phosphor-usage.py and ~/.claude/phosphor-usage.json (relay address and token), and sets statusLine
# in ~/.claude/settings.json, unless another status line is set there (then it only says so). Needs python3.
# To undo: remove the statusLine entry from ~/.claude/settings.json and the two files.
set -e
URL="@URL@"
TOKEN="${1:-}"
DIR="$HOME/.claude"
mkdir -p "$DIR"
curl -fsS "$URL/statusline.py" -o "$DIR/phosphor-usage.py"
umask 077
printf '{"url": "%s", "token": "%s"}\n' "$URL" "$TOKEN" > "$DIR/phosphor-usage.json"
python3 - "$DIR" "$URL" <<'EOF'
import json, os, sys
d, url = sys.argv[1], sys.argv[2]
path = os.path.join(d, "settings.json")
try:
    with open(path) as f:
        settings = json.load(f)
except FileNotFoundError:
    settings = {}
command = "python3 " + os.path.join(d, "phosphor-usage.py")
current = settings.get("statusLine") or {}
if current and current.get("command") != command:
    print("A status line is already set:", current.get("command"))
    print("Left as it is. To send the limits too, have it pass its input to:", command)
    sys.exit(0)
settings["statusLine"] = {"type": "command", "command": command}
with open(path + ".tmp", "w") as f:
    json.dump(settings, f, indent=2)
    f.write("\n")
os.replace(path + ".tmp", path)
print("Claude Code status line set; the plan limits now go to", url)
EOF
