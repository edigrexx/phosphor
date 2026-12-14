#ifdef BOARD_TOUCH349

#include "PageKit.h"
#include "ClockFaces.h"
#include "RetroScene.h"
#include "Theme.h"
#include "ThemeFonts.h"

using namespace vfd;
using px::rgb;

namespace pagekit {

Look lk;

void setLook()
{
  theme::Id t = theme::current();
  lk = {};
  lk.vfd = t == theme::VFD, lk.amiga = t == theme::AMIGA, lk.atari = t == theme::ATARI, lk.c64 = t == theme::C64;
  if (lk.vfd) {
    lk.bright = LIT, lk.dim = DIM, lk.accent = HOT, lk.ghost = GHOST, lk.halo = HALO, lk.accent_halo = HOTH;
    lk.good = LIT, lk.warn = HOT, lk.bad = HOT;
  } else if (lk.amiga) {
    lk.bright = rgb(255, 255, 255), lk.dim = rgb(153, 153, 170), lk.accent = rgb(255, 153, 0), lk.ghost = rgb(85, 85, 102);
    lk.good = rgb(102, 204, 68), lk.warn = rgb(255, 153, 0), lk.bad = rgb(255, 68, 68);
  } else if (lk.atari) {
    lk.bright = rgb(236, 236, 236), lk.dim = rgb(144, 144, 144), lk.accent = rgb(252, 188, 148), lk.ghost = rgb(68, 68, 68);
    lk.good = rgb(184, 252, 184), lk.warn = rgb(252, 188, 148), lk.bad = rgb(224, 136, 136);
  } else {
    lk.bright = rgb(255, 255, 255), lk.dim = rgb(108, 94, 181), lk.accent = rgb(184, 199, 111), lk.ghost = rgb(80, 70, 150);
    lk.good = rgb(154, 210, 132), lk.warn = rgb(184, 199, 111), lk.bad = rgb(184, 105, 98);
  }
}

void machineStyle()
{
  if (!lk.vfd) setStyle({ lk.atari ? &VFD_FONT : lk.amiga ? &AMIGA_FONT : &C64_FONT, false, false, false });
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

void say(const String &s, int x, int y, int p, uint16_t c, uint16_t halo)
{
  if (lk.vfd) text(s.c_str(), x, y, p, p == 2 ? 2 : p - 1, { c, halo });
  else MachineLabelPitch(s, x, y, c, lk.amiga, p);
}

void marquee(const String &s, int x, int y, int w, int p, uint16_t c, uint16_t halo)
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

}  // namespace pagekit

#endif
