#pragma once

// The Spotify page in the current theme's look: the cover (64 px shown 2x, in the theme's colors), title, artist,
// progress and five buttons: previous, play/pause, next, like, shuffle. Spotify.h has the data.

#include <Arduino.h>
#include "Spotify.h"

enum class SpotifyButton : int8_t { None = -1, Prev, Toggle, Next, Like, Shuffle };

// time = the corner clock, signin_host = where to sign in ("phosphor-1a2b.local"), show_volume = the volume bar in place
// of the artist line (a swipe is changing it).
void SpotifyFace_Draw(const SpotifyNow &n, const String &time, const String &signin_host, bool show_volume);
SpotifyButton SpotifyFace_Hit(int x, int y);  // a tap above the buttons is play/pause

// The clock page's line about what plays ("artist - title"), "" when nothing does.
String SpotifyFace_NowLine(const SpotifyNow &n);
// Draws that line with a play mark in the theme's font, scrolling when it is wider than w.
void SpotifyFace_DrawNowLine(const String &line, int x, int y, int w, uint16_t color);
