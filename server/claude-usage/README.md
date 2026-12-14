# claude-usage relay

Keeps the latest Claude plan limits for the gadget's **Claude** page: the 5-hour session, the week (all models) and
the per-model weeks (Fable, ...).

There is no public API for the limits of a Pro or Max plan. Two things feed the relay:

- **`usagepoll.py`**, the main source. It runs Claude Code's own `/usage` command (`claude -p /usage`, which runs
  locally: no model turn, nothing billed) every two minutes on a machine where Claude Code is signed in. It sends
  every window, the per-model weeks included, whichever computer or app (terminal, desktop app, claude.ai) the work
  happens in.
- **`statusline.py`**, optional, for the terminal. Claude Code passes the 5-hour and 7-day limits to its status line
  command (`rate_limits` in the [status line data](https://code.claude.com/docs/en/statusline)) after each answer. The
  status line sends them within seconds, between two polls. The desktop app runs Claude Code without a status line,
  so this part does nothing there.

Python standard library only; no other dependencies.

## Run it

On a server that is always on, for example with Docker Compose:

```bash
PUSH_TOKEN=$(openssl rand -hex 16) docker compose up -d --build
```

Write down the token. With Dokploy, create an Application from this repository with the build path
`server/claude-usage` (Dockerfile), publish port 8787, set the `PUSH_TOKEN` environment variable and mount a volume at
`/data`.

## Poll the limits

On the server (or any machine that is always on), install Claude Code and sign in once with the Pro/Max account:

```bash
curl -fsSL https://claude.ai/install.sh | bash
~/.local/bin/claude auth login
```

Then run `usagepoll.py` every two minutes, for example from cron with `poll.sh` (it is in the server's
`~/claude-usage`, next to `.env` with `PUSH_TOKEN`):

```bash
( crontab -l 2>/dev/null; echo "*/2 * * * * $HOME/claude-usage/poll.sh" ) | crontab -
```

`python3 usagepoll.py --url http://127.0.0.1:8787 --token <token> -v` polls once and prints what it read. Errors go
to `poll.log`. When the sign-in expires, the poll reports `no limits in /usage output` until you run
`claude auth login` again.

## Hook up a terminal (optional)

```bash
curl -fsS http://<server>:8787/install.sh | sh -s <token>
```

This sets Claude Code's status line to `~/.claude/phosphor-usage.py`, which shows `Opus 5.5 · 5h 29% · 7d 4%` and
sends the limits. It leaves an existing status line alone.

## API

| Request | Answer |
|---|---|
| `GET /usage` | `{"now", "updated_at", "source", "windows": [{"key", "label", "used_percentage", "resets_at", "length_s"}], "five_hour", "seven_day"}`. Windows: `five_hour` (label `session`), `seven_day` (`week`), then `seven_day_<model>` (`fable`, ...), at most 4. A window whose reset time has passed reads 0 %, with `resets_at` 0. |
| `POST /push` | `{"rate_limits": {"five_hour": {"used_percentage", "resets_at"}, "seven_day_fable": {...}}, "source": "<computer>"}` with the header `X-Token: <token>`. Windows not sent keep their last value. |
| `GET /` | a small status page |
