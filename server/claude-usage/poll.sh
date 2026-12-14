#!/bin/sh
# cron: reads the plan limits with Claude Code /usage and pushes them to the relay on this host
cd "$HOME/claude-usage" || exit 1
set -a; . ./.env; set +a
export PATH="$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin"
[ -f poll.log ] && [ "$(wc -c < poll.log)" -gt 200000 ] && tail -n 200 poll.log > poll.log.1 && mv poll.log.1 poll.log
exec flock -n /tmp/phosphor-usagepoll.lock python3 usagepoll.py --url http://127.0.0.1:8787 --token "$PUSH_TOKEN" >> poll.log 2>&1
