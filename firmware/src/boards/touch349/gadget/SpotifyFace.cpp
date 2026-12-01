#ifdef BOARD_TOUCH349

#include "SpotifyFace.h"
#include <esp_heap_caps.h>
#include "ClockFaces.h"
#include "RetroScene.h"
#include "Settings.h"
#include "Theme.h"
#include "ThemeFonts.h"
#include "Vfd.h"

using namespace vfd;
using px::rgb;

namespace {

constexpr int COVER_PX = 2 * SPOTIFY_COVER;                   // the cover on screen: 128 px
constexpr int COVER_X = 16, COVER_Y = 22;
constexpr int COL_X = 160, COL_R = 624;                       // the text column
constexpr int BTN_Y = 126, BTN_H = 36, BTN_W = 84, BTN_STEP = 95;   // the buttons

const char *const PREV[] = { "#....#", "#...##", "#..###", "#.####", "#..###", "#...##", "#....#" };
const char *const PLAY[] = { "#.....", "###...", "#####.", "######", "#####.", "###...", "#....." };
const char *const PAUSE[] = { "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##" };
const char *const HEART[] = { ".##.##.", "#######", "#######", "#######", ".#####.", "..###..", "...#..." };
const char *const HEART_O[] = { ".##.##.", "#..#..#", "#.....#", "#.....#", ".#...#.", "..#.#..", "...#..." };
const char *const SHUFFLE[] = { "......#..", "##...####", "..#.#..#.", "...#.....", "..#.#..#.", "##...####", "......#.." };
const char *const NOTE[] = { "...#####", "...#...#", "...#...#", "...#...#", ".###.###", "####.###", ".##...#." };
const char *const MARK[] = { "#...", "##..", "###.", "####", "###.", "##..", "#..." };

// Colors of the current theme, the same ones its radio page uses.
struct Look {
  bool vfd, amiga, atari, c64;
  uint16_t bright, dim, accent, ghost, halo, accent_halo;
};
Look lk;

void setLook()
{
  theme::Id t = theme::current();
  lk = {};
  lk.vfd = t == theme::VFD, lk.amiga = t == theme::AMIGA, lk.atari = t == theme::ATARI, lk.c64 = t == theme::C64;
  if (lk.vfd) lk.bright = LIT, lk.dim = DIM, lk.accent = HOT, lk.ghost = GHOST, lk.halo = HALO, lk.accent_halo = HOTH;
  else if (lk.amiga) lk.bright = rgb(255, 255, 255), lk.dim = rgb(153, 153, 170), lk.accent = rgb(255, 153, 0), lk.ghost = rgb(85, 85, 102);
  else if (lk.atari) lk.bright = rgb(236, 236, 236), lk.dim = rgb(144, 144, 144), lk.accent = rgb(252, 188, 148), lk.ghost = rgb(68, 68, 68);
  else lk.bright = rgb(255, 255, 255), lk.dim = rgb(108, 94, 181), lk.accent = rgb(184, 199, 111), lk.ghost = rgb(80, 70, 150);
}

// Text in the theme's font: the VFD dot font with its glow, or the machine font (lower case kept, Amiga shadow).
void say(const String &s, int x, int y, int p, uint16_t c, uint16_t halo = NONE)
{
  if (lk.vfd) text(s.c_str(), x, y, p, p == 2 ? 2 : p - 1, { c, halo });
  else MachineLabelPitch(s, x, y, c, lk.amiga, p);
}

// One line in a box of width w; wider lines scroll round.
void marquee(const String &s, int x, int y, int w, int p, uint16_t c, uint16_t halo = NONE)
{
  int tw = textWidth(s.c_str(), p);
  clip(x, max(0, y - 3 * p), x + w, min(H, y + 8 * p + 3));  // room above for the breve of Й and the dots of Ё
  if (tw <= w) {
    say(s, x, y, p, c, halo);
  } else {
    int span = tw + 16 * p, off = (millis() / 28) % span;
    say(s, x - off, y, p, c, halo);
    say(s, x - off + span, y, p, c, halo);
  }
  noClip();
}

String mmss(uint32_t ms)
{
  char b[12];
  uint32_t s = ms / 1000;
  snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
  return b;
}

// ---- the cover, converted once per track and theme ----

const uint16_t C64_PAL[16][3] = { { 0, 0, 0 },       { 255, 255, 255 }, { 136, 57, 50 },   { 103, 182, 189 },
                                  { 139, 63, 150 },  { 85, 160, 73 },   { 64, 49, 141 },   { 191, 206, 114 },
                                  { 139, 84, 41 },   { 87, 66, 0 },     { 184, 105, 98 },  { 80, 80, 80 },
                                  { 120, 120, 120 }, { 148, 224, 137 }, { 120, 105, 196 }, { 159, 159, 159 } };
uint16_t *raw = nullptr, *shown = nullptr;  // PSRAM: the cover as fetched, and in the theme's colors
uint32_t raw_gen = ~0u;
int shown_theme = -1;
bool have = false;

void refreshCover(const SpotifyNow &n)
{
  if (!raw) {
    raw = (uint16_t *)heap_caps_malloc(SPOTIFY_COVER * SPOTIFY_COVER * 2, MALLOC_CAP_SPIRAM);
    shown = (uint16_t *)heap_caps_malloc(SPOTIFY_COVER * SPOTIFY_COVER * 2, MALLOC_CAP_SPIRAM);
    if (!raw || !shown) return;
  }
  int t = theme::current();
  if (n.cover_gen == raw_gen && t == shown_theme) return;
  if (n.cover_gen != raw_gen) {
    have = Spotify_Cover(raw);
    raw_gen = n.cover_gen;
  }
  shown_theme = t;
  if (!have) return;
  for (int i = 0; i < SPOTIFY_COVER * SPOTIFY_COVER; i++) {
    uint16_t c = raw[i];
    int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
    if (lk.vfd) {
      shown[i] = (r * 77 + g * 150 + b * 29) >> 8;  // brightness only: lit dots on the glass
    } else if (lk.c64) {
      int best = 0, bd = 1 << 30;
      for (int k = 0; k < 16; k++) {
        int dr = r - C64_PAL[k][0], dg = g - C64_PAL[k][1], db = b - C64_PAL[k][2];
        int d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
        if (d < bd) bd = d, best = k;
      }
      shown[i] = rgb(C64_PAL[best][0], C64_PAL[best][1], C64_PAL[best][2]);
    } else {
      shown[i] = rgb((r >> 4) * 17, (g >> 4) * 17, (b >> 4) * 17);  // 4 bits a channel, as the Amiga had
    }
  }
}

void drawCover()
{
  if (!have) {
    frame(COVER_X, COVER_Y, COVER_PX, COVER_PX, lk.ghost);
    sprite(NOTE, 7, COVER_X + (COVER_PX - 8 * 8) / 2, COVER_Y + (COVER_PX - 7 * 8) / 2, 8, lk.dim);
    return;
  }
  uint16_t *cv = canvas();
  static const int BIAS[4] = { -48, 16, 48, -16 };  // 2x2 ordered dither for the VFD tones
  for (int y = 0; y < SPOTIFY_COVER; y++) {
    for (int x = 0; x < SPOTIFY_COVER; x++) {
      uint16_t v = shown[y * SPOTIFY_COVER + x];
      uint16_t *p = cv + (COVER_Y + 2 * y) * W + COVER_X + 2 * x;
      if (lk.vfd) {
        for (int k = 0; k < 4; k++) {
          int l = (int)v + BIAS[k];
          p[(k >> 1) * W + (k & 1)] = l > 170 ? LIT : l > 100 ? DIM : l > 40 ? GHOST : BG;
        }
      } else {
        p[0] = p[1] = p[W] = p[W + 1] = v;
      }
    }
  }
  frame(COVER_X - 1, COVER_Y - 1, COVER_PX + 2, COVER_PX + 2, lk.vfd ? GHOST : lk.dim);
}

void background()
{
  if (lk.vfd) {
    clear();
  } else if (lk.c64) {
    clear(rgb(53, 40, 121));
  } else if (lk.amiga) {
    if (!RetroPicture_Draw("radio_amiga") && !RetroWorld_Draw()) clear();
    MachinePanel(8, 4, W - 16, H - 8);
  } else {
    if (!RetroWorld_Draw()) clear(0);
    MachineShade(0, 0, W, H);
  }
}

void button(int i, const SpotifyNow &n)
{
  int bx = COL_X + i * BTN_STEP;
  bool on = (i == 3 && n.liked == 1) || (i == 4 && n.shuffle);
  if (lk.vfd) frame(bx, BTN_Y, BTN_W, BTN_H, on ? DIM : GHOST);
  else if (lk.amiga) MachinePanel(bx, BTN_Y, BTN_W, BTN_H);
  else if (lk.c64) frame(bx, BTN_Y, BTN_W, BTN_H, lk.dim);
  const char *const *icon = PREV;
  int cols = 6;
  bool flip = false;
  uint16_t col = n.active || n.can_wake ? lk.bright : lk.ghost;
  switch (i) {
    case 0: if (n.no_prev) col = lk.ghost; break;
    case 1: icon = n.playing ? PAUSE : PLAY; break;
    case 2: flip = true; if (n.no_next) col = lk.ghost; break;
    case 3:
      icon = n.liked == 1 ? HEART : HEART_O, cols = 7;
      col = n.liked == 1 ? lk.accent : n.liked == 0 ? lk.bright : lk.ghost;
      break;
    case 4: icon = SHUFFLE, cols = 9, col = !n.active || n.no_shuffle ? lk.ghost : n.shuffle ? lk.accent : lk.dim; break;
  }
  const int s = 3;
  sprite(icon, 7, bx + (BTN_W - cols * s) / 2, BTN_Y + (BTN_H - 7 * s) / 2, s, col, flip);
}

}  // namespace

void SpotifyFace_Draw(const SpotifyNow &n, const String &time, const String &host, bool show_volume)
{
  setLook();
  Style saved = style();
  background();
  if (!lk.vfd) setStyle({ lk.atari ? &VFD_FONT : lk.amiga ? &AMIGA_FONT : &C64_FONT, false, false, false });
  refreshCover(n);
  drawCover();

  // top line: the device, or what went wrong; the clock on the right
  String top;
  uint16_t topc = lk.dim;
  if (n.error[0]) top = n.error, topc = lk.accent;
  else if (n.active) top = String(n.playing ? "" : L("PAUSED: ", "ПАУЗА: ")) + n.device;
  int tw = textWidth(time.c_str(), 2);
  marquee(top, COL_X, 10, COL_R - COL_X - tw - 16, 2, topc);
  say(time, COL_R - tw, 10, 2, lk.dim);

  if (n.link == SpotifyLink::NoApp || n.link == SpotifyLink::SignedOut || n.link == SpotifyLink::SigningIn) {
    say("SPOTIFY", COL_X, 40, 3, lk.bright, lk.halo);
    marquee(n.link == SpotifyLink::SigningIn ? String(L("WAITING FOR THE SIGN-IN...", "ЖДУ ВХОДА В SPOTIFY..."))
                                            : String(L("SIGN IN: ", "ВОЙДИ: ")) + host + "/settings",
            COL_X, 78, COL_R - COL_X, 2, lk.dim);
    setStyle(saved);
    return;
  }

  marquee(n.active ? String(n.title) : String(L("NOTHING PLAYING", "НИЧЕГО НЕ ИГРАЕТ")), COL_X, 36, COL_R - COL_X, 3, lk.bright, lk.halo);
  if (show_volume && n.volume >= 0) {
    int end = COL_X + textWidth(L("VOL", "ЗВУК"), 2) + 10;
    say(L("VOL", "ЗВУК"), COL_X, 72, 2, lk.bright);
    for (int i = 0; i < 20; i++) {
      bool lit = n.volume >= (i + 1) * 5;
      if (lit && lk.vfd) rect(end + i * 12 - 1, 71, 10, 16, HALO);
      rect(end + i * 12, 72, 8, 14, lit ? (lk.vfd ? LIT : lk.accent) : lk.ghost);
    }
  } else {
    String line = n.active     ? String(n.artist)
                  : n.can_wake ? String(L("PLAY: ON ", "ПЛЕЙ: НА ")) + n.device
                               : String(L("OPEN SPOTIFY ON A COMPUTER OR PHONE", "ОТКРОЙ SPOTIFY НА КОМПЕ ИЛИ ТЕЛЕФОНЕ"));
    marquee(line, COL_X, 72, COL_R - COL_X, 2, n.active ? lk.dim : lk.ghost == lk.dim ? lk.bright : lk.dim);
  }

  if (n.active && n.duration_ms) {
    String a = mmss(n.progress_ms), b = mmss(n.duration_ms);
    const int y = 98;
    int bw = textWidth(b.c_str(), 2), x0 = COL_X + textWidth(a.c_str(), 2) + 12, x1 = COL_R - bw - 12;
    say(a, COL_X, y, 2, lk.dim);
    say(b, COL_R - bw, y, 2, lk.dim);
    int fill = (int)((int64_t)(x1 - x0) * min(n.progress_ms, n.duration_ms) / n.duration_ms);
    if (lk.vfd) {
      rect(x0, y + 6, x1 - x0, 2, GHOST);
      rect(x0, y + 3, fill, 8, HALO);
      rect(x0, y + 4, fill, 6, LIT);
      rect(x0 + fill - 2, y, 4, 14, HOT);
    } else {
      rect(x0, y + 5, x1 - x0, 4, lk.ghost);
      rect(x0, y + 3, fill, 8, lk.accent);
    }
  }
  for (int i = 0; i < 5; i++) button(i, n);
  setStyle(saved);
}

SpotifyButton SpotifyFace_Hit(int x, int y)
{
  if (y < BTN_Y - 8 || x < COL_X) return SpotifyButton::Toggle;
  int i = (x - COL_X) / BTN_STEP;
  if (i > 4 || (x - COL_X) % BTN_STEP > BTN_W + 6) return SpotifyButton::None;
  return (SpotifyButton)i;
}

String SpotifyFace_NowLine(const SpotifyNow &n)
{
  if (n.link != SpotifyLink::Ok || !n.active || !n.playing || !n.title[0]) return "";
  return n.artist[0] ? String(n.artist) + " - " + n.title : String(n.title);
}

void SpotifyFace_DrawNowLine(const String &line, int x, int y, int w, uint16_t color)
{
  setLook();
  sprite(MARK, 7, x, y, 2, color);
  marquee(line, x + 16, y, w - 16, 2, color);
}

#endif
