#pragma once

// The Claude page's data: the plan limits kept by the claude-usage relay on a home server (server/claude-usage in this
// repository). The relay merges what the Claude Code status line on each computer pushes after every answer (5-hour
// and weekly windows) with what it reads from the account itself when it has a token (per-model weekly windows such as
// Fable, extra usage). A small task reads GET <relay>/usage over plain HTTP: every few seconds while the page is on
// screen, once a minute otherwise. The relay address is the "claude=" line of the settings file.

#include <Arduino.h>

constexpr int CLAUDE_WINDOWS = 4;

struct ClaudeWindow {
  char label[16] = "";     // "session", "week", or a model ("fable")
  float pct = 0;
  uint32_t resets_at = 0;  // epoch s; 0 = the window has reset since the last report
  uint32_t length_s = 0;   // 5 h or 7 days
};

struct ClaudeUsage {
  enum class Link : uint8_t { NoUrl, NoServer, Ok } link = Link::NoUrl;
  ClaudeWindow windows[CLAUDE_WINDOWS];
  int count = 0;
  bool extra_on = false;      // extra usage (paid past the plan) is switched on
  float extra_used = -1, extra_limit = -1;  // in dollars, -1 = unknown
  bool poll_on = false, poll_ok = false;    // the relay reads the account itself, and that works
  uint32_t updated_at = 0;  // when the newest numbers came (epoch s), 0 = never
  uint32_t now = 0;         // epoch s at the time of this call, on the relay's clock
  char source[40] = "";     // which computer sent them, or "server"
};

void ClaudeUsage_Begin();
void ClaudeUsage_Tick();         // main loop: hands a changed relay address to the task
void ClaudeUsage_Fast(bool on);  // the page is on screen: read every few seconds (and right now)
ClaudeUsage ClaudeUsage_Get();
