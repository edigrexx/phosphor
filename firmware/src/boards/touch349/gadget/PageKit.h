#pragma once

// Shared pieces of the pages drawn in every theme's look (Spotify, Claude): the theme's colors as its radio page uses
// them, text in its font, a scrolling line and the page background.

#include <Arduino.h>
#include "Vfd.h"

namespace pagekit {

struct Look {
  bool vfd, amiga, atari, c64;
  uint16_t bright, dim, accent, ghost, halo, accent_halo;
  uint16_t good, warn, bad;  // a level that is fine, getting high, nearly full
};
extern Look lk;

void setLook();       // reads the current theme into lk
void machineStyle();  // the machine themes' font for vfd::text and textWidth (nothing for VFD)
void background();    // the page ground: VFD glass, C64 blue, the Amiga picture under a panel, Atari shaded
// Text in the theme's font: the VFD dot font with its glow, or the machine font (lower case kept, Amiga shadow).
void say(const String &s, int x, int y, int p, uint16_t c, uint16_t halo = vfd::NONE);
// One line in a box of width w; wider lines scroll round.
void marquee(const String &s, int x, int y, int w, int p, uint16_t c, uint16_t halo = vfd::NONE);

}  // namespace pagekit
