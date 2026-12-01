#ifdef BOARD_TOUCH349

#include "Spotify.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <freertos/idf_additions.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include "rom/tjpgd.h"

// The full CA bundle the core links in (mbedtls component): certificates are checked like a browser would.
extern const uint8_t ca_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t ca_bundle_end[] asm("_binary_x509_crt_bundle_end");

#define API "https://api.spotify.com/v1"
#define SCOPES "user-read-playback-state user-modify-playback-state user-read-currently-playing user-library-read user-library-modify"
#define POLL_PLAYING_MS 3000
#define POLL_IDLE_MS 8000
#define POLL_SLOW_MS 30000    // neither the player nor the clock is on screen
#define POLL_AFTER_MS 700     // after a command: look again soon
#define VOLUME_SETTLE_MS 400  // a volume swipe is sent once it has been still this long
#define COVER_MAX_BYTES 65536

// Everything ArduinoJson allocates goes to PSRAM: the internal heap is scarce.
struct SpiRamAllocator : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void deallocate(void *p) override { heap_caps_free(p); }
  void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
};
static SpiRamAllocator spiram;

enum Cmd : uint8_t { C_POLL, C_TOGGLE, C_NEXT, C_PREV, C_SHUFFLE, C_LIKE, C_CODE, C_LOGOUT };

static QueueHandle_t queue = nullptr;
static SemaphoreHandle_t mx = nullptr;
static Preferences prefs;

// Shared between the worker, the UI and HTTP (under mx).
static SpotifyNow cur;
static uint32_t cur_at_ms = 0;  // when cur.progress_ms was measured
static String client_id, refresh_token, verifier, code_pending, wake_device;
static bool token_dirty = false;  // refresh_token changed: Spotify_Tick writes it
static uint16_t *cover = nullptr;
static bool cover_ok = false;
static volatile bool fast = false;
static volatile int volume_want = -1;
static volatile uint32_t volume_at = 0;

// Worker only.
static String access_token, track_id, cover_url;  // cover_url: the cover now shown (fetched and decoded)
static int cover_tries = 0;
static uint32_t access_until = 0, backoff_until = 0;
// One TLS client for all three hosts: each NetworkClientSecure keeps a few KB of mbedTLS state in internal RAM.
static NetworkClientSecure *tls = nullptr;
static String tls_host;  // where tls is connected (kept alive between API calls)

// The client, ready for host: a connection to another host is closed first.
static NetworkClientSecure &to(const char *host)
{
  if (tls_host != host) {
    tls->stop();
    tls_host = host;
  }
  return *tls;
}

struct Lock {
  Lock() { xSemaphoreTake(mx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mx); }
};

static void setError(const char *fmt, ...)
{
  char b[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof(b), fmt, ap);
  va_end(ap);
  Lock l;
  strlcpy(cur.error, b, sizeof(cur.error));
  Serial.printf("spotify: %s\n", b);
}

// Typographic marks the pixel fonts do not have, as plain ones: dashes, quotes, the ellipsis.
static void plain(char *s, size_t size)
{
  static const char *const FROM[] = { "\u2014", "\u2013", "\u2019", "\u2018", "\u201C", "\u201D", "\u00AB", "\u00BB", "\u2026", "\u00A0" };
  static const char *const TO[] = { "-", "-", "'", "'", "\"", "\"", "\"", "\"", "...", " " };
  String t = s;
  for (int i = 0; i < 10; i++) t.replace(FROM[i], TO[i]);
  strlcpy(s, t.c_str(), size);
}

static String enc(const String &s)
{
  String o;
  o.reserve(s.length() * 3);
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((uint8_t)c) || c == '-' || c == '_' || c == '.' || c == '~') {
      o += c;
    } else {
      char b[4];
      snprintf(b, sizeof(b), "%%%02X", (uint8_t)c);
      o += b;
    }
  }
  return o;
}


// ---------------------------------------------------------------------------------------------------------------------
// Tokens
// ---------------------------------------------------------------------------------------------------------------------

static int tokenRequest(const String &form, JsonDocument &doc)
{
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(to("accounts.spotify.com"), "https://accounts.spotify.com/api/token")) return -1;
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = http.POST(form);
  String body = code > 0 ? http.getString() : String();
  http.end();
  tls->stop();
  tls_host = "";
  doc.clear();
  if (body.length()) deserializeJson(doc, body);
  return code;
}

// A token answer: the access token for now, and the refresh token when Spotify sends a new one (it rotates with PKCE).
static void adopt(JsonDocument &doc)
{
  access_token = doc["access_token"] | "";
  access_until = millis() + (doc["expires_in"] | 3600) * 1000UL;
  const char *rt = doc["refresh_token"] | "";
  Lock l;
  if (*rt && refresh_token != rt) {
    refresh_token = rt;
    token_dirty = true;
  }
  cur.link = SpotifyLink::Ok;
  cur.error[0] = 0;
}

static bool token()
{
  if (access_token.length() && (int32_t)(access_until - millis()) > 60000) return true;
  String rt, cid;
  {
    Lock l;
    rt = refresh_token;
    cid = client_id;
  }
  if (!rt.length() || !cid.length()) return false;
  JsonDocument doc(&spiram);
  int code = tokenRequest("grant_type=refresh_token&refresh_token=" + enc(rt) + "&client_id=" + enc(cid), doc);
  if (code == 200 && doc["access_token"].is<const char *>()) {
    adopt(doc);
    return true;
  }
  if (code == 400 || code == 401) {  // invalid_grant: the access was revoked; sign in again
    Lock l;
    refresh_token = "";
    token_dirty = true;
    cur.link = SpotifyLink::SignedOut;
  }
  setError("token: %d %s", code, (const char *)(doc["error"] | ""));
  return false;
}

static void exchange(const String &code)
{
  String cid, ver;
  {
    Lock l;
    cid = client_id;
    ver = verifier;
  }
  JsonDocument doc(&spiram);
  int status = tokenRequest("grant_type=authorization_code&code=" + enc(code) + "&redirect_uri=" + enc(SPOTIFY_REDIRECT) +
                              "&client_id=" + enc(cid) + "&code_verifier=" + enc(ver),
                            doc);
  if (status == 200 && doc["refresh_token"].is<const char *>()) {
    adopt(doc);
    Serial.println("spotify: signed in");
    return;
  }
  {
    Lock l;
    cur.link = SpotifyLink::SignedOut;
  }
  setError("sign-in: %d %s", status, (const char *)(doc["error_description"] | doc["error"] | ""));
}

// ---------------------------------------------------------------------------------------------------------------------
// Web API
// ---------------------------------------------------------------------------------------------------------------------

// One call: the HTTP status (negative: no connection); the body into *out when asked for. A 401 renews the token once.
static int api(const char *method, const String &path, String *out = nullptr, const String &body = String())
{
  for (int attempt = 0; attempt < 2; attempt++) {
    if (!token()) return -401;
    HTTPClient http;
    http.setReuse(true);  // keep the TLS connection between calls: a handshake costs a second
    http.setConnectTimeout(8000);
    http.setTimeout(8000);
    const char *keep[] = { "Retry-After" };
    http.collectHeaders(keep, 1);
    if (!http.begin(to("api.spotify.com"), String(API) + path)) return -1;
    http.addHeader("Authorization", "Bearer " + access_token);
    if (body.length()) http.addHeader("Content-Type", "application/json");
    else if (strcmp(method, "GET")) http.addHeader("Content-Length", "0");  // without it PUT/POST get 411
    int code = http.sendRequest(method, (uint8_t *)body.c_str(), body.length());
    if (code == 401 && attempt == 0) {
      http.end();
      access_until = 0;
      continue;
    }
    if (code == 429) backoff_until = millis() + max(1L, http.header("Retry-After").toInt()) * 1000;
    if (out && code > 0) *out = http.getString();
    http.end();
    if (code < 0) {  // a dead keep-alive connection: a fresh one next time
      tls->stop();
      tls_host = "";
    }
    return code;
  }
  return 401;
}

static bool ok(int code) { return code >= 200 && code < 300; }

// Nothing is loaded anywhere: look for a device that could start (the Spotify app open on a computer or phone).
static void nothingActive()
{
  String body, dev_id, dev_name;
  if (api("GET", "/me/player/devices", &body) == 200) {
    JsonDocument doc(&spiram);
    if (!deserializeJson(doc, body)) {
      for (JsonObject d : doc["devices"].as<JsonArray>()) {
        if (d["is_restricted"] | false) continue;
        const char *type = d["type"] | "";
        if (!dev_id.length() || !strcmp(type, "Computer")) {
          dev_id = d["id"] | "";
          dev_name = d["name"] | "";
        }
      }
    }
  }
  bool gone = false;
  {
    Lock l;
    gone = cur.active || cover_ok;
    cur.active = cur.playing = false;
    cur.title[0] = cur.artist[0] = 0;
    strlcpy(cur.device, dev_name.c_str(), sizeof(cur.device));
    plain(cur.device, sizeof(cur.device));
    cur.progress_ms = cur.duration_ms = 0;
    cur.liked = -1;
    cur.can_wake = dev_id.length() > 0;
    wake_device = dev_id;
    cur.link = SpotifyLink::Ok;
    cur.error[0] = 0;
    cover_ok = false;
    if (gone) cur.cover_gen++;
  }
  track_id = cover_url = "";
}

struct JpegSrc {
  const uint8_t *data;
  size_t len, pos;
  uint16_t *out;
  int w, h;
};

static UINT jpegIn(JDEC *jd, BYTE *buf, UINT n)
{
  auto *s = (JpegSrc *)jd->device;
  n = min((size_t)n, s->len - s->pos);
  if (buf) memcpy(buf, s->data + s->pos, n);
  s->pos += n;
  return n;
}

static UINT jpegOut(JDEC *jd, void *bitmap, JRECT *r)
{
  auto *s = (JpegSrc *)jd->device;
  const uint8_t *rgb = (const uint8_t *)bitmap;  // the ROM decoder gives RGB888
  for (int y = r->top; y <= r->bottom; y++) {
    for (int x = r->left; x <= r->right; x++, rgb += 3) {
      if (x < s->w && y < s->h) s->out[y * s->w + x] = ((rgb[0] & 0xF8) << 8) | ((rgb[1] & 0xFC) << 3) | (rgb[2] >> 3);
    }
  }
  return 1;
}

// Downloads the cover JPEG and decodes it into cover[] (scaled to SPOTIFY_COVER square, nearest pixel).
static bool fetchCover(const String &url)
{
  {
    Lock l;
    if (cover_ok) cur.cover_gen++;
    cover_ok = false;
  }
  if (!url.length()) return true;
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(to("i.scdn.co"), url)) return false;
  int code = http.GET(), len = http.getSize();
  if (code != 200 || len <= 0 || len > COVER_MAX_BYTES) {
    http.end();
    tls->stop();
    tls_host = "";
    setError("cover: %d (%d bytes)", code, len);
    return false;
  }
  auto *buf = (uint8_t *)heap_caps_malloc(len, MALLOC_CAP_SPIRAM);
  NetworkClient *st = http.getStreamPtr();
  int got = 0;
  uint32_t t0 = millis();
  while (buf && st && got < len && millis() - t0 < 8000) {
    int n = st->read(buf + got, len - got);
    if (n > 0) got += n;
    else delay(5);
  }
  http.end();
  tls->stop();
  tls_host = "";
  if (!buf || got < len) {
    heap_caps_free(buf);
    return false;
  }
  JDEC jd;
  void *pool = heap_caps_malloc(6000, MALLOC_CAP_SPIRAM);
  JpegSrc src = { buf, (size_t)len, 0, nullptr, 0, 0 };
  bool done = false;
  if (pool && jd_prepare(&jd, jpegIn, pool, 6000, &src) == JDR_OK) {
    uint8_t scale = 0;
    while (scale < 3 && (int)(jd.width >> (scale + 1)) >= SPOTIFY_COVER) scale++;
    src.w = (jd.width + (1 << scale) - 1) >> scale;
    src.h = (jd.height + (1 << scale) - 1) >> scale;
    src.out = (uint16_t *)heap_caps_calloc(src.w * src.h, 2, MALLOC_CAP_SPIRAM);
    if (src.out && jd_decomp(&jd, jpegOut, scale) == JDR_OK) {
      Lock l;
      for (int y = 0; y < SPOTIFY_COVER; y++)
        for (int x = 0; x < SPOTIFY_COVER; x++)
          cover[y * SPOTIFY_COVER + x] = src.out[(y * src.h / SPOTIFY_COVER) * src.w + x * src.w / SPOTIFY_COVER];
      cover_ok = true;
      cur.cover_gen++;
      done = true;
    }
    heap_caps_free(src.out);
  }
  if (!done) setError("cover: cannot decode");
  heap_caps_free(pool);
  heap_caps_free(buf);
  return done;
}

static void poll()
{
  String body;
  int code = api("GET", "/me/player?additional_types=episode&market=from_token", &body);
  if (code == 204 || (code == 200 && !body.length())) {
    nothingActive();
    return;
  }
  if (code != 200) {
    if (code != -401) setError(code < 0 ? "no connection (%d)" : "player: %d", code);
    return;
  }
  JsonDocument filter;
  filter["is_playing"] = true;
  filter["progress_ms"] = true;
  filter["shuffle_state"] = true;
  filter["repeat_state"] = true;
  filter["currently_playing_type"] = true;
  filter["actions"]["disallows"] = true;
  JsonObject fd = filter["device"].to<JsonObject>();
  fd["id"] = true;
  fd["name"] = true;
  fd["volume_percent"] = true;
  fd["supports_volume"] = true;
  JsonObject fi = filter["item"].to<JsonObject>();
  fi["id"] = true;
  fi["name"] = true;
  fi["duration_ms"] = true;
  fi["artists"][0]["name"] = true;
  fi["album"]["images"][0]["url"] = true;
  fi["album"]["images"][0]["width"] = true;
  fi["images"][0]["url"] = true;  // podcast episodes carry their own pictures
  fi["images"][0]["width"] = true;
  fi["show"]["name"] = true;
  JsonDocument doc(&spiram);
  DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  if (err) {
    setError("player: %s (%u B)", err.c_str(), body.length());
    return;
  }
  JsonObject item = doc["item"];
  bool episode = !strcmp(doc["currently_playing_type"] | "", "episode");
  String id = item["id"] | "", artists;
  if (episode) {
    artists = item["show"]["name"] | "";
  } else {
    for (JsonObject a : item["artists"].as<JsonArray>()) {
      if (artists.length()) artists += ", ";
      artists += a["name"] | "";
    }
  }
  // the smallest picture is 64 px: just what the page shows
  String img;
  int best = 1 << 30;
  JsonArray images = episode ? item["images"].as<JsonArray>() : item["album"]["images"].as<JsonArray>();
  for (JsonObject im : images) {
    int w = im["width"] | 0;
    if (w > 0 && w < best) best = w, img = im["url"] | "";
    else if (!img.length()) img = im["url"] | "";
  }
  bool new_track = id != track_id;
  if (new_track) cover_tries = 0;
  {
    Lock l;
    cur.active = true;
    cur.playing = doc["is_playing"] | false;
    strlcpy(cur.title, item["name"] | "", sizeof(cur.title));
    strlcpy(cur.artist, artists.c_str(), sizeof(cur.artist));
    strlcpy(cur.device, doc["device"]["name"] | "", sizeof(cur.device));
    plain(cur.title, sizeof(cur.title));
    plain(cur.artist, sizeof(cur.artist));
    plain(cur.device, sizeof(cur.device));
    cur.progress_ms = doc["progress_ms"] | 0;
    cur.duration_ms = item["duration_ms"] | 0;
    cur_at_ms = millis();
    cur.shuffle = doc["shuffle_state"] | false;
    const char *rep = doc["repeat_state"] | "off";
    cur.repeat = !strcmp(rep, "track") ? 2 : !strcmp(rep, "context") ? 1 : 0;
    if (volume_want < 0) cur.volume = (doc["device"]["supports_volume"] | false) ? (int)(doc["device"]["volume_percent"] | -1) : -1;
    cur.can_wake = false;
    JsonObject dis = doc["actions"]["disallows"];
    cur.no_shuffle = dis["toggling_shuffle"] | false;
    cur.no_prev = dis["skipping_prev"] | false;
    cur.no_next = dis["skipping_next"] | false;
    cur.link = SpotifyLink::Ok;
    cur.error[0] = 0;
    if (new_track) cur.liked = -1;
  }
  if (img != cover_url && cover_tries < 3) {  // a failed download is tried again on the next polls
    cover_tries++;
    if (fetchCover(img)) cover_url = img;
  }
  if (!new_track) return;
  track_id = id;
  if (id.length() && !episode) {
    String r;
    // Since February 2026 (development-mode apps) the library is /me/library with Spotify URIs; /me/tracks answers 403.
    int code = api("GET", "/me/library/contains?uris=spotify%3Atrack%3A" + id, &r);
    if (code == 200) {
      Lock l;
      cur.liked = r.indexOf("true") >= 0 ? 1 : 0;
    } else {
      setError("liked: %d %.30s", code, r.c_str());
    }
  }
}

static void run(Cmd c)
{
  int code = 0;
  String resp;  // Spotify's answer: its error message is shown when a command is refused
  SpotifyNow n;
  {
    Lock l;
    n = cur;
  }
  switch (c) {
    case C_POLL: poll(); return;
    case C_CODE: {
      String code_str;
      {
        Lock l;
        code_str = code_pending;
        code_pending = "";
      }
      exchange(code_str);
      return;
    }
    case C_LOGOUT:
      access_token = track_id = cover_url = "";
      access_until = 0;
      return;
    case C_TOGGLE:
      if (!n.active) {  // start on the device found idle (Spotify open, nothing loaded)
        String dev;
        {
          Lock l;
          dev = wake_device;
        }
        if (!dev.length()) {
          setError("no Spotify device is on");
          return;
        }
        code = api("PUT", "/me/player", &resp, "{\"device_ids\":[\"" + dev + "\"],\"play\":true}");
        break;
      }
      code = api("PUT", n.playing ? "/me/player/pause" : "/me/player/play", &resp);
      if (ok(code)) {  // show it at once; the next poll confirms
        Lock l;
        cur.progress_ms += cur.playing ? millis() - cur_at_ms : 0;
        cur_at_ms = millis();
        cur.playing = !n.playing;
      }
      break;
    case C_NEXT: code = api("POST", "/me/player/next", &resp); break;
    case C_PREV: code = api("POST", "/me/player/previous", &resp); break;
    case C_SHUFFLE:
      if (n.no_shuffle) {
        setError("shuffle: not here");
        return;
      }
      code = api("PUT", String("/me/player/shuffle?state=") + (n.shuffle ? "false" : "true"), &resp);
      if (ok(code)) {
        Lock l;
        cur.shuffle = !n.shuffle;
      }
      break;
    case C_LIKE:
      if (!track_id.length() || n.liked < 0) return;
      code = api(n.liked == 1 ? "DELETE" : "PUT", "/me/library?uris=spotify%3Atrack%3A" + track_id, &resp);
      if (ok(code)) {
        Lock l;
        cur.liked = n.liked == 1 ? 0 : 1;
      }
      break;
  }
  if (ok(code) || code == -401) return;
  JsonDocument doc(&spiram);
  const char *msg = !deserializeJson(doc, resp) ? (doc["error"]["message"] | "") : "";
  if (code == 404) setError("no active device");
  else setError("%d %s", code, *msg ? msg : code == 403 ? "refused" : "");
}

static void worker(void *)
{
  tls = new NetworkClientSecure();
  tls->setCACertBundle(ca_bundle_start, ca_bundle_end - ca_bundle_start);
  uint32_t next_poll = 0;
  for (;;) {
    int32_t wait = (int32_t)(next_poll - millis());
    if (volume_want >= 0) wait = min(wait, (int32_t)50);
    uint8_t c;
    bool got = xQueueReceive(queue, &c, pdMS_TO_TICKS(constrain(wait, 0, 1000))) == pdTRUE;
    if (WiFi.status() != WL_CONNECTED) {
      next_poll = millis() + 2000;
      continue;
    }
    bool signed_in;
    {
      Lock l;
      signed_in = refresh_token.length() > 0;
    }
    if (got) {
      if (signed_in || c == C_CODE || c == C_LOGOUT) {
        run((Cmd)c);
        next_poll = millis() + POLL_AFTER_MS;
      }
      continue;
    }
    if (volume_want >= 0 && millis() - volume_at >= VOLUME_SETTLE_MS) {
      int v = volume_want;
      int code = api("PUT", "/me/player/volume?volume_percent=" + String(v));
      if (volume_want == v) volume_want = -1;
      if (!ok(code) && code != -401) setError("volume: %d", code);
      next_poll = millis() + POLL_AFTER_MS;
      continue;
    }
    if ((int32_t)(millis() - next_poll) < 0) continue;
    if (!signed_in || (int32_t)(backoff_until - millis()) > 0) {
      next_poll = millis() + 2000;
      continue;
    }
    poll();
    bool playing;
    {
      Lock l;
      playing = cur.playing;
    }
    next_poll = millis() + (fast ? (playing ? POLL_PLAYING_MS : POLL_IDLE_MS) : POLL_SLOW_MS);
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Interface
// ---------------------------------------------------------------------------------------------------------------------

static void send(Cmd c)
{
  if (!queue) return;
  uint8_t v = c;
  xQueueSend(queue, &v, 0);
}

void Spotify_Begin()
{
  mx = xSemaphoreCreateMutex();
  queue = xQueueCreate(8, 1);
  cover = (uint16_t *)heap_caps_malloc(SPOTIFY_COVER * SPOTIFY_COVER * 2, MALLOC_CAP_SPIRAM);
  prefs.begin("spotify", false);
  client_id = prefs.getString("cid", "");
  refresh_token = prefs.getString("rt", "");
  cur.link = !client_id.length() ? SpotifyLink::NoApp : !refresh_token.length() ? SpotifyLink::SignedOut : SpotifyLink::Ok;
  // The stack in PSRAM (TLS and JSON want a big one): this task must never write flash, NVS is saved by Spotify_Tick.
  if (xTaskCreatePinnedToCoreWithCaps(worker, "spotify", 16384, nullptr, 1, nullptr, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
    Serial.println("spotify: no task");
}

void Spotify_Tick()
{
  if (!mx) return;
  String rt;
  {
    Lock l;
    if (!token_dirty) return;
    token_dirty = false;
    rt = refresh_token;
  }
  if (rt.length()) prefs.putString("rt", rt);
  else prefs.remove("rt");
}

void Spotify_Fast(bool on)
{
  if (on && !fast) send(C_POLL);  // back on screen: fresh state now
  fast = on;
}

SpotifyNow Spotify_Now()
{
  if (!mx) return SpotifyNow();
  Lock l;
  SpotifyNow n = cur;
  if (n.playing) n.progress_ms = min(n.duration_ms, n.progress_ms + (millis() - cur_at_ms));
  if (volume_want >= 0) n.volume = volume_want;
  return n;
}

bool Spotify_Cover(uint16_t *out)
{
  if (!mx) return false;
  Lock l;
  if (!cover_ok) return false;
  memcpy(out, cover, SPOTIFY_COVER * SPOTIFY_COVER * 2);
  return true;
}

void Spotify_Toggle() { send(C_TOGGLE); }
void Spotify_Next() { send(C_NEXT); }
void Spotify_Prev() { send(C_PREV); }
void Spotify_ShuffleToggle() { send(C_SHUFFLE); }
void Spotify_LikeToggle() { send(C_LIKE); }

void Spotify_SetVolume(int pct)
{
  volume_want = constrain(pct, 0, 100);
  volume_at = millis();
}

static String randomString(int n)
{
  static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  String s;
  for (int i = 0; i < n; i++) s += A[esp_random() % 62];
  return s;
}

// PKCE: base64url(sha256(verifier)) without padding.
static String challengeOf(const String &v)
{
  uint8_t h[32];
  mbedtls_sha256((const unsigned char *)v.c_str(), v.length(), h, 0);
  unsigned char b64[64];
  size_t n = 0;
  mbedtls_base64_encode(b64, sizeof(b64), &n, h, sizeof(h));
  String s;
  for (size_t i = 0; i < n; i++) {
    char c = b64[i];
    if (c == '=') continue;
    s += c == '+' ? '-' : c == '/' ? '_' : c;
  }
  return s;
}

String Spotify_StatusJson()
{
  static const char *const LINKS[] = { "noapp", "signedout", "signingin", "ok", "error" };
  SpotifyNow n = Spotify_Now();
  JsonDocument doc;
  doc["link"] = LINKS[(int)n.link];
  doc["active"] = n.active;
  doc["playing"] = n.playing;
  doc["title"] = n.title;
  doc["artist"] = n.artist;
  doc["device"] = n.device;
  doc["progress_ms"] = n.progress_ms;
  doc["duration_ms"] = n.duration_ms;
  doc["shuffle"] = n.shuffle;
  doc["volume"] = n.volume;
  doc["liked"] = n.liked;
  doc["can_wake"] = n.can_wake;
  doc["no_shuffle"] = n.no_shuffle;
  doc["error"] = n.error;
  String s;
  serializeJson(doc, s);
  return s;
}

String Spotify_Command(const String &arg)
{
  if (!mx) return "{\"error\":\"not started\"}";
  if (arg.startsWith("login:")) {
    String id = arg.substring(6);
    id.trim();
    if (id.length() < 16 || id.length() > 64) return "{\"error\":\"client id?\"}";
    String v = randomString(64);
    {
      Lock l;
      client_id = id;
      verifier = v;
      cur.link = SpotifyLink::SigningIn;
      cur.error[0] = 0;
    }
    prefs.putString("cid", id);
    String url = "https://accounts.spotify.com/authorize?response_type=code&client_id=" + enc(id) + "&scope=" + enc(SCOPES) +
                 "&redirect_uri=" + enc(SPOTIFY_REDIRECT) + "&code_challenge_method=S256&code_challenge=" + challengeOf(v);
    return "{\"url\":\"" + url + "\"}";
  }
  if (arg.startsWith("code:")) {
    String s = arg.substring(5);
    s.trim();
    if (s.indexOf("error=") >= 0) return "{\"error\":\"Spotify said no: " + s.substring(s.indexOf("error=") + 6) + "\"}";
    int i = s.indexOf("code=");
    if (i >= 0) {
      s = s.substring(i + 5);
      int amp = s.indexOf('&');
      if (amp >= 0) s = s.substring(0, amp);
    }
    bool have_verifier;
    {
      Lock l;
      have_verifier = verifier.length() > 0;
      code_pending = s;
    }
    if (!s.length()) return "{\"error\":\"no code in that address\"}";
    if (!have_verifier) return "{\"error\":\"press Sign in first (the device restarted since)\"}";
    send(C_CODE);
    return "{\"ok\":true}";
  }
  if (arg == "logout") {
    {
      Lock l;
      refresh_token = "";
      token_dirty = true;
      cur = SpotifyNow();
      cur.link = client_id.length() ? SpotifyLink::SignedOut : SpotifyLink::NoApp;
      cover_ok = false;
    }
    send(C_LOGOUT);
  } else if (arg == "toggle" || arg == "play" || arg == "pause") {
    SpotifyNow n = Spotify_Now();
    if (arg == "toggle" || (arg == "play") != n.playing) Spotify_Toggle();
  } else if (arg == "next") {
    Spotify_Next();
  } else if (arg == "prev") {
    Spotify_Prev();
  } else if (arg == "shuffle") {
    Spotify_ShuffleToggle();
  } else if (arg == "like") {
    Spotify_LikeToggle();
  } else if (arg.startsWith("vol=")) {
    Spotify_SetVolume(arg.substring(4).toInt());
  } else if (arg.length() && arg != "state") {
    return "{\"error\":\"login:<id> | code:<url> | logout | toggle | play | pause | next | prev | shuffle | like | vol=NN\"}";
  }
  return Spotify_StatusJson();
}

#endif
