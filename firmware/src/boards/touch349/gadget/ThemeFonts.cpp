#ifdef BOARD_TOUCH349
#include "ThemeFonts.h"
#include "CyrFont.h"

// Cyrillic first (CyrFont.h, capitals only: lower case is shown as upper case), then the machine font itself.
template <size_t N>
static const uint8_t *cyrRows(const CyrGlyph8 (&table)[N], uint32_t cp)
{
  if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20;  // а..я
  else if (cp == 0x451) cp = 0x401;             // ё
  for (const auto &g : table) {
    if (g.cp == cp) return g.rows;
  }
  return nullptr;
}

static const uint8_t *c64Rows(uint32_t cp)
{
  return cp >= 0x400 && cp < 0x460 ? cyrRows(CYR_C64, cp) : theme_fonts::c64_rows(cp);
}

static const uint8_t *amigaRows(uint32_t cp)
{
  return cp >= 0x400 && cp < 0x460 ? cyrRows(CYR_AMIGA, cp) : theme_fonts::amiga_rows(cp);
}

const vfd::Font C64_FONT = { 8, 8, 8, 0, c64Rows };
const vfd::Font AMIGA_FONT = { 8, 8, 8, 0, amigaRows };
#endif
