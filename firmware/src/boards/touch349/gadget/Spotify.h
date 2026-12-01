#pragma once

// Spotify remote: shows what plays on the user's Spotify (any device: a computer, a phone, a speaker with Spotify
// Connect) and controls it through the Web API. Nothing plays on the gadget itself. Controls need Spotify Premium.
//
// Sign-in, once, from the settings page (PKCE, so no client secret on the device):
//   1. the user makes an app at developer.spotify.com with the redirect URI SPOTIFY_REDIRECT and enters its client ID;
//   2. /cmd name=spotify arg=login:<client id> answers the authorize URL; the user approves in a browser, which then
//      lands on 127.0.0.1 (a page that does not load) with ?code=... in its address;
//   3. /cmd name=spotify arg=code:<that address or the code> trades it for tokens.
// The client ID and the refresh token live in NVS ("spotify"). Certificates are checked against the built-in CA bundle.
//
// API as of the February 2026 changes for development-mode apps: player endpoints as before, likes through
// /me/library?uris=spotify:track:ID (the old /me/tracks paths answer 403).
//
// A worker task (its stack in PSRAM, so it never touches flash: NVS is written from Spotify_Tick in the main loop)
// polls GET /me/player every few seconds while the player or clock page is on screen, more slowly otherwise, fetches
// the 64x64 cover of each new track and runs the commands.

#include <Arduino.h>

#define SPOTIFY_REDIRECT "http://127.0.0.1:8888/callback"
constexpr int SPOTIFY_COVER = 64;  // cover side in px

enum class SpotifyLink : uint8_t { NoApp, SignedOut, SigningIn, Ok, Error };

struct SpotifyNow {
  SpotifyLink link = SpotifyLink::NoApp;
  bool active = false;   // a device has something loaded (playing or paused)
  bool playing = false;
  char title[128] = "", artist[128] = "", device[48] = "";
  uint32_t progress_ms = 0, duration_ms = 0;  // progress as of this call (counted on while playing)
  bool shuffle = false;
  uint8_t repeat = 0;    // 0 off, 1 the playlist/album, 2 the track
  int volume = -1;       // 0..100, -1 = unknown or the device has no volume
  int8_t liked = -1;     // -1 unknown
  bool can_wake = false; // nothing active, but a device is known to start playing on
  bool no_shuffle = false, no_prev = false, no_next = false;  // what the current context does not allow
  uint32_t cover_gen = 0;  // changes whenever the cover changes
  char error[64] = "";
};

void Spotify_Begin();  // main task: loads the sign-in, starts the worker
void Spotify_Tick();   // main loop: writes a renewed refresh token to NVS
void Spotify_Fast(bool on);  // the player or clock page is on screen: poll every few seconds

SpotifyNow Spotify_Now();
// The current cover (SPOTIFY_COVER x SPOTIFY_COVER RGB565) into out; false while there is none.
bool Spotify_Cover(uint16_t *out);

void Spotify_Toggle();  // play / pause; with nothing active, starts playing on the last known device
void Spotify_Next();
void Spotify_Prev();
void Spotify_ShuffleToggle();
void Spotify_LikeToggle();
void Spotify_SetVolume(int pct);  // sent once the value has been still for a moment

// HTTP /cmd name=spotify: login:<client id> | code:<url or code> | logout | toggle | play | pause | next | prev |
// shuffle | like | vol=NN. Answers JSON.
String Spotify_Command(const String &arg);
// JSON fields (without braces) for the state: link, playing, title, artist, device, progress, duration, liked...
String Spotify_StatusJson();
