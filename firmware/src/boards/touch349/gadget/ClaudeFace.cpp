#ifdef BOARD_TOUCH349

#include "ClaudeFace.h"
#include <time.h>
#include "PageKit.h"
#include "Settings.h"
#include "Vfd.h"

using namespace vfd;
using namespace pagekit;

namespace {

constexpr int X0 = 16, X1 = 624;
constexpr int SEGS = 40, SEG_STEP = 15, SEG_W = 12;  // the bar: 40 segments of 2.5 %, 597 px
const char *const STAR[] = { "...#...", ".#.#.#.", "..###..", "#######", "..###..", ".#.#.#.", "...#..." };

String two(int v) { return (v < 10 ? "0" : "") + String(v); }

String ago(int32_t s)
{
  if (s < 0) s = 0;
  if (s < 60) return String((int)s) + L(" S AGO", " С НАЗАД");
  if (s < 3600) return String((int)(s / 60)) + L(" MIN AGO", " МИН НАЗАД");
  if (s < 86400) return String((int)(s / 3600)) + L(" H AGO", " Ч НАЗАД");
  return String((int)(s / 86400)) + L(" D AGO", " ДН НАЗАД");
}

// When a window resets, as on a clock: "18:20" within a day, "FRI 00:00" further away.
String resetTime(uint32_t at, uint32_t now)
{
  static const char *const EN[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
  static const char *const RU[] = { "ВС", "ПН", "ВТ", "СР", "ЧТ", "ПТ", "СБ" };
  time_t t = at;
  struct tm tm;
  localtime_r(&t, &tm);
  String hm = two(tm.tm_hour) + ":" + two(tm.tm_min);
  return at - now < 86400 ? hm : String((settings::ru() ? RU : EN)[tm.tm_wday]) + " " + hm;
}

// How far into the window we are: "4:41 OF 5:00" for the 5 hours, "DAY 4 OF 7" for a week.
String passed(const ClaudeWindow &w, uint32_t now)
{
  if (!w.length_s || w.resets_at <= now) return "";
  int32_t gone = (int32_t)w.length_s - (int32_t)(w.resets_at - now);
  if (gone < 0) gone = 0;
  if (w.length_s <= 86400) {
    int total = w.length_s / 60, m = gone / 60;
    return String(m / 60) + ":" + two(m % 60) + L(" OF ", " ИЗ ") + total / 60 + ":" + two(total % 60);
  }
  return String(L("DAY ", "ДЕНЬ ")) + (gone / 86400 + 1) + L(" OF ", " ИЗ ") + w.length_s / 86400;
}

String name(const char *label)
{
  if (!strcmp(label, "session")) return L("SESSION", "СЕССИЯ");
  if (!strcmp(label, "week")) return L("WEEK", "НЕДЕЛЯ");
  String s = label;
  s.toUpperCase();
  return s;
}

// A line ending at x1, or scrolling from x0 when it does not fit.
void right(const String &s, int x0, int x1, int y, uint16_t c)
{
  int w = textWidth(s.c_str(), 2);
  if (w <= x1 - x0) say(s, x1 - w, y, 2, c);
  else marquee(s, x0, y, x1 - x0, 2, c);
}

void row(const ClaudeWindow &w, uint32_t now, int y, int bar_h)
{
  int pct = (int)lroundf(w.pct);
  uint16_t fill = pct >= 85 ? lk.bad : pct >= 60 ? lk.warn : lk.good;
  uint16_t glow = fill == LIT ? HALO : HOTH;
  String n = name(w.label) + " ";
  say(n, X0, y, 2, lk.dim);
  String p = String(pct) + "%";
  int px = X0 + textWidth(n.c_str(), 2);
  say(p, px, y, 2, fill, lk.vfd ? glow : NONE);
  String info;
  if (!w.resets_at) {
    info = L("NEW WINDOW", "НОВОЕ ОКНО");
  } else {
    info = String(L("RESET ", "СБРОС ")) + resetTime(w.resets_at, now);
    String g = passed(w, now);
    if (g.length()) info += ", " + g;
  }
  right(info, px + textWidth(p.c_str(), 2) + 16, X1, y, lk.dim);

  int by = y + 19, lit = constrain((int)(w.pct * SEGS / 100 + 0.5f), 0, SEGS);
  for (int i = 0; i < SEGS; i++) {
    int x = X0 + i * SEG_STEP;
    if (i < lit && lk.vfd) rect(x - 1, by - 1, SEG_W + 2, bar_h + 2, glow);
    rect(x, by, SEG_W, bar_h, i < lit ? fill : lk.ghost);
  }
  // how much of the window has passed: a fill left of this tick is under pace
  if (w.resets_at > now && w.length_s) {
    float f = 1.0f - (float)(w.resets_at - now) / w.length_s;
    int x = X0 + (int)(constrain(f, 0.0f, 1.0f) * (SEGS * SEG_STEP - (SEG_STEP - SEG_W)));
    rect(x - 1, by - 4, 3, bar_h + 8, lk.bright);
  }
}

}  // namespace

void ClaudeFace_Draw(const ClaudeUsage &u, const String &host)
{
  setLook();
  Style saved = style();
  background();
  machineStyle();

  sprite(STAR, 7, X0, 8, 2, lk.accent);
  say("CLAUDE", X0 + 22, 8, 2, lk.bright, lk.halo);
  String status;
  uint16_t sc = lk.dim;
  if (u.link == ClaudeUsage::Link::NoUrl) {
    status = String(L("SET THE SERVER: ", "УКАЖИ СЕРВЕР: ")) + host + "/settings", sc = lk.accent;
  } else if (u.link == ClaudeUsage::Link::NoServer) {
    status = L("THE SERVER DOES NOT ANSWER", "СЕРВЕР НЕ ОТВЕЧАЕТ"), sc = lk.accent;
  } else if (!u.updated_at) {
    status = L("WAITING FOR CLAUDE CODE", "ЖДУ ДАННЫХ ИЗ CLAUDE CODE");
  } else {
    status = ago((int32_t)(u.now - u.updated_at));
    if (u.extra_on && u.extra_limit > 0)
      status = String(L("EXTRA ", "ДОП ")) + String(u.extra_used, u.extra_used < 10 ? 2 : 0) + "/" + String((int)u.extra_limit) + " USD  " + status;  // no $ in the dot font
    if (u.poll_on && !u.poll_ok) status = String(L("ACCOUNT? ", "АККАУНТ? ")) + status, sc = lk.accent;
  }
  right(status, X0 + 130, X1, 8, sc);

  int n = min(u.count, 3);
  int pitch = n >= 3 ? 46 : 64, bar_h = n >= 3 ? 16 : 24;
  for (int i = 0; i < n; i++) row(u.windows[i], u.now, 32 + i * pitch, bar_h);
  setStyle(saved);
}

#endif
