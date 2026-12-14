# claude-usage relay

Keeps the latest Claude plan limits for the gadget's **Claude** page.

There is no public API for the limits of a Pro or Max plan. Claude Code passes them to its status line command
(`rate_limits` in the [status line data](https://code.claude.com/docs/en/statusline)) after each answer. So a status
line on each computer where you use Claude Code sends them here when they change, and the gadget reads them from here.
Each answer reaches the gadget within a few seconds. Usage in claude.ai counts toward the same limits, but it shows up
only after the next answer in Claude Code.

Python standard library only; no other dependencies.

## Run it

On a server that is always on, for example with Docker Compose:

```bash
PUSH_TOKEN=$(openssl rand -hex 16) docker compose up -d --build
```

Write down the token, because each computer needs it. With Dokploy, create an Application from this repository with
the build path `server/claude-usage` (Dockerfile), publish port 8787, set the `PUSH_TOKEN` environment variable and
mount a volume at `/data`.

## Per-model limits and extra usage (optional, unofficial)

The status line has only the 5-hour and the all-model weekly windows. With a token from `claude setup-token` in
`CLAUDE_CODE_OAUTH_TOKEN`, the relay also reads the account's usage every `POLL_SECONDS` (90 by default) from the
endpoint that Claude Code's `/usage` screen uses. That adds the per-model weekly windows (Fable, ...) and the extra
usage. The endpoint is not documented and may change; if it stops answering, the pushes still work. `GET /debug` shows
the last answer as received. Keep the token on the server only, because it gives access to the subscription.

```bash
echo "CLAUDE_CODE_OAUTH_TOKEN=<token>" >> .env && docker compose up -d
```

## Hook up a computer

```bash
curl -fsS http://<server>:8787/install.sh | sh -s <token>
```

This sets Claude Code's status line to `~/.claude/phosphor-usage.py`, which shows `Opus 5.5 · 5h 29% · 7d 4%` and
sends the limits. It leaves an existing status line alone.

## API

| Request | Answer |
|---|---|
| `GET /usage` | `{"now", "updated_at", "source", "windows": [{"key", "label", "used_percentage", "resets_at", "length_s"}], "extra": {"enabled", "used", "limit"} or null, "poll": {"enabled", "ok", "at", "error"}}`. A window whose reset time has passed reads 0 %, with `resets_at` 0. Pushed windows win over polled ones when newer. |
| `GET /debug` | the last polled answer as received |
| `POST /push` | `{"rate_limits": {...}, "source": "<computer>"}` with the header `X-Token: <token>` |
| `GET /` | a small status page |
