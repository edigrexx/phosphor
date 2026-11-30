// Phosphor receiver: an ESP32-C3 Super Mini and a VS1003B (or VS1053B) codec module that play the sound of a Phosphor
// desk gadget on a hi-fi speaker. The module's 3.5 mm jack goes to the speaker's AUX / Line in.
//
// The gadget sends 48 kHz 16-bit PCM over UDP (protocol in firmware/src/boards/touch349/gadget/Receiver.h). This box
// finds the gadget by mDNS (_phosphor-pcm._udp), sends it a heartbeat every second, keeps TARGET_MS of sound in a
// buffer against Wi-Fi hiccups and feeds it to the codec as an endless WAV file. The two boards' clocks differ a little:
// the sound is resampled by up to 0.1% (inaudible) to keep the buffer on its target.
//
// First start, or no known Wi-Fi: it opens the network "Phosphor-Receiver"; join it with a phone and pick your Wi-Fi
// (the gadget's address there can stay empty). Holding BOOT for 3 s forgets the Wi-Fi and opens that network again.
//
// Wiring, module pin -> Super Mini pin:
//   5V -> 5V   DGND -> G   SCK -> 4   MISO -> 5   MOSI -> 6   XCS -> 7   XDCS -> 10   DREQ -> 3   XRST -> 1
//
// Blue LED: fast blinking = looking for Wi-Fi or the gadget, a short blink every 2 s = ready and quiet, on = playing,
// double blink = the codec module does not answer (check the wires), on steady at start = setup network is open.
//
// Build: ./build.sh (compile), ./build.sh /dev/cu.usbmodemXXXX (flash over USB) or ./build.sh phosphor-receiver.local
// (over Wi-Fi; needs OTA_PASSWORD in secrets.h, the same file flashed once over USB).

#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiUdp.h>
#if __has_include("secrets.h")
#include "secrets.h"
#endif

#define PIN_SCK 4
#define PIN_MISO 5
#define PIN_MOSI 6
#define PIN_XCS 7
#define PIN_XDCS 10
#define PIN_DREQ 3
#define PIN_XRST 1
#define PIN_LED 8   // lit when low
#define PIN_BOOT 9  // low when pressed

#define PORT 5005
#define RATE 48000
#define RING_BYTES (96 * 1024)  // 0.5 s of stereo
#define TARGET_MS 250           // sound kept ahead of the codec
#define PPM_PER_MS 20           // tempo correction per ms the averaged buffer is off target ...
#define MAX_PPM 1000            // ... up to 0.1%
#define IDLE_AFTER_MS 1500      // no sound from the gadget this long: stop the codec

// VS10xx serial control interface
#define SCI_MODE 0x0
#define SCI_STATUS 0x1
#define SCI_BASS 0x2
#define SCI_CLOCKF 0x3
#define SCI_WRAM 0x6
#define SCI_WRAMADDR 0x7
#define SCI_VOL 0xB
#define SM_RESET 0x0004
#define SM_SDINEW 0x0800

static WiFiUDP udp;
static Preferences prefs;
static String gadget_host;  // from the setup page; empty = find the gadget by mDNS
static IPAddress gadget_ip;
static bool gadget_known = false;
static uint32_t discover_ms = 0, hb_ms = 0, log_ms = 0, last_packet_ms = 0;

static int codec = -1;  // chip version from SCI_STATUS: 3 = VS1003, 4 = VS1053; -1 = no answer
static const SPISettings SPI_SLOW(1000000, MSBFIRST, SPI_MODE0), SPI_FAST(4000000, MSBFIRST, SPI_MODE0);
static const SPISettings *spi = &SPI_SLOW;

static uint8_t ring[RING_BYTES];
static size_t r_head = 0, r_tail = 0, r_fill = 0;

static int channels = 2;
static uint32_t next_seq = 0;
static bool seq_known = false;
static uint32_t lost = 0, underruns = 0, wav_bytes = 0;

enum class Phase : uint8_t { Idle, Buffering, Playing };
static Phase phase = Phase::Idle;
// Integer math only: the C3 has no FPU, and float resampling at 96k samples a second starved the codec.
static int32_t avg_q8 = 0;           // averaged buffer fill in bytes, x256
static int32_t prev_f[2], cur_f[2];  // the source frames the output sits between ...
static uint32_t frac_q = 0;          // ... and where, 1.0 = 65536

// ---------- ring buffer (p = nullptr: zeros in, or bytes thrown away out) ----------

static void ringPut(const uint8_t *p, size_t n)
{
  n = min(n, (size_t)RING_BYTES - r_fill) & ~(size_t)3;  // whole frames only, or the channels swap
  while (n) {
    size_t k = min(n, (size_t)RING_BYTES - r_head);
    if (p) {
      memcpy(ring + r_head, p, k);
      p += k;
    } else {
      memset(ring + r_head, 0, k);
    }
    r_head = (r_head + k) % RING_BYTES;
    r_fill += k;
    n -= k;
  }
}

static size_t ringGet(uint8_t *p, size_t n)
{
  n = min(n, r_fill);
  size_t done = n;
  while (n) {
    size_t k = min(n, (size_t)RING_BYTES - r_tail);
    if (p) {
      memcpy(p, ring + r_tail, k);
      p += k;
    }
    r_tail = (r_tail + k) % RING_BYTES;
    r_fill -= k;
    n -= k;
  }
  return done;
}

static void ringClear() { r_head = r_tail = r_fill = 0; }

// ---------- codec ----------

static bool waitDreq(uint32_t ms)
{
  uint32_t t0 = millis();
  while (!digitalRead(PIN_DREQ)) {
    if (millis() - t0 >= ms) return false;
    delayMicroseconds(20);
  }
  return true;
}

static void sciWrite(uint8_t reg, uint16_t v)
{
  waitDreq(50);
  SPI.beginTransaction(*spi);
  digitalWrite(PIN_XCS, LOW);
  SPI.transfer(0x02);
  SPI.transfer(reg);
  SPI.transfer(v >> 8);
  SPI.transfer(v & 0xFF);
  digitalWrite(PIN_XCS, HIGH);
  SPI.endTransaction();
}

static uint16_t sciRead(uint8_t reg)
{
  waitDreq(50);
  SPI.beginTransaction(*spi);
  digitalWrite(PIN_XCS, LOW);
  SPI.transfer(0x03);
  SPI.transfer(reg);
  uint16_t v = SPI.transfer(0xFF) << 8;
  v |= SPI.transfer(0xFF);
  digitalWrite(PIN_XCS, HIGH);
  SPI.endTransaction();
  return v;
}

static void sdiWrite(const uint8_t *p, size_t n)  // n <= 32 while DREQ is high
{
  SPI.beginTransaction(*spi);
  digitalWrite(PIN_XDCS, LOW);
  SPI.writeBytes(p, n);
  digitalWrite(PIN_XDCS, HIGH);
  SPI.endTransaction();
}

// Software reset and clock setup; also ends whatever the codec was playing. False when the module does not answer.
static bool codecSetup()
{
  spi = &SPI_SLOW;
  if (!waitDreq(100)) return false;
  sciWrite(SCI_MODE, SM_SDINEW | SM_RESET);
  delay(2);
  if (!waitDreq(100)) return false;
  sciWrite(SCI_VOL, 0x1234);  // a value it has to give back
  if (sciRead(SCI_VOL) != 0x1234) return false;
  codec = (sciRead(SCI_STATUS) >> 4) & 0x0F;
  if (codec == 4) {
    // VS1053 boards that leave GPIO0 floating can start in MIDI mode: drive GPIO 0/1 low and reset again
    sciWrite(SCI_WRAMADDR, 0xC017);
    sciWrite(SCI_WRAM, 3);
    sciWrite(SCI_WRAMADDR, 0xC019);
    sciWrite(SCI_WRAM, 0);
    sciWrite(SCI_MODE, SM_SDINEW | SM_RESET);
    delay(2);
    waitDreq(100);
  }
  sciWrite(SCI_CLOCKF, codec == 4 ? 0x8800 : 0x9800);  // 12.288 MHz crystal: x3.5 (VS1053), x3.0 + 1.5 (VS1003)
  delay(2);
  waitDreq(100);
  spi = &SPI_FAST;
  sciWrite(SCI_BASS, 0);
  sciWrite(SCI_VOL, 0x0000);  // full level: the gadget sets the volume
  return true;
}

static void codecBegin()
{
  pinMode(PIN_XCS, OUTPUT);
  digitalWrite(PIN_XCS, HIGH);
  pinMode(PIN_XDCS, OUTPUT);
  digitalWrite(PIN_XDCS, HIGH);
  pinMode(PIN_XRST, OUTPUT);
  digitalWrite(PIN_XRST, LOW);
  pinMode(PIN_DREQ, INPUT_PULLDOWN);  // no module: reads low, so the setup gives up
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);
  delay(5);
  digitalWrite(PIN_XRST, HIGH);
  delay(5);
  // The analog part stays powered even when quiet: on these boards the jack's common is GBUF (a 1.2 V virtual
  // ground), and a powered-down GBUF leaves the speaker's input floating, which hums.
  if (!codecSetup()) codec = -1;
  Serial.printf("codec: %s\n", codec == 3 ? "VS1003" : codec == 4 ? "VS1053" : codec < 0 ? "no answer, check the wiring" : "unknown VS10xx");
}

static void put16(uint8_t *p, uint16_t v)
{
  p[0] = v & 0xFF;
  p[1] = v >> 8;
}

static void put32(uint8_t *p, uint32_t v)
{
  put16(p, v & 0xFFFF);
  put16(p + 2, v >> 16);
}

// The header of a WAV file with no end: 48 kHz, 16 bit, the stream's channels.
static void codecStartWav()
{
  uint8_t h[44];
  memcpy(h, "RIFF", 4);
  put32(h + 4, 0xFFFFFFFF);
  memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 16);
  put16(h + 20, 1);  // PCM
  put16(h + 22, channels);
  put32(h + 24, RATE);
  put32(h + 28, RATE * channels * 2);
  put16(h + 32, channels * 2);
  put16(h + 34, 16);
  memcpy(h + 36, "data", 4);
  put32(h + 40, 0xFFFFFFFF);
  for (int i = 0; i < 44; i += 32) {
    waitDreq(100);
    sdiWrite(h + i, min(32, 44 - i));
  }
  wav_bytes = 0;
}

// ---------- network ----------

static void discover()
{
  uint32_t every = gadget_known ? 60000 : 5000;  // a known gadget is looked up again now and then (new address)
  if (discover_ms && millis() - discover_ms < every) return;
  if (gadget_known && phase != Phase::Idle) return;  // not while playing: the lookup blocks for a moment
  discover_ms = millis();
  IPAddress ip;
  bool found = false;
  if (gadget_host.length()) {
    String h = gadget_host;
    if (h.endsWith(".local")) {
      h.remove(h.length() - 6);
      ip = MDNS.queryHost(h, 2000);
      found = ip != IPAddress();
    } else {
      found = WiFi.hostByName(h.c_str(), ip) == 1;
    }
  } else if (MDNS.queryService("phosphor-pcm", "udp") > 0) {
    ip = MDNS.address(0);
    found = true;
  }
  if (found && (!gadget_known || ip != gadget_ip)) Serial.printf("gadget: %s\n", ip.toString().c_str());
  if (found) {
    gadget_ip = ip;
    gadget_known = true;
  }
}

static void heartbeat()
{
  if (!gadget_known || millis() - hb_ms < 1000) return;
  hb_ms = millis();
  // "PHRX", version, status, fill %, 0, then packets lost and underruns so far (uint16 little endian each)
  uint8_t hb[12] = { 'P', 'H', 'R', 'X', 1, (uint8_t)((codec >= 0 ? 1 : 0) | (phase == Phase::Playing ? 2 : 0)),
                     (uint8_t)(r_fill * 100 / RING_BYTES), 0 };
  put16(hb + 8, lost & 0xFFFF);
  put16(hb + 10, underruns & 0xFFFF);
  udp.beginPacket(gadget_ip, PORT);
  udp.write(hb, sizeof(hb));
  udp.endPacket();
}

static void receive()
{
  static uint8_t pkt[1500];
  int size;
  while ((size = udp.parsePacket()) > 0) {
    int got = udp.read(pkt, sizeof(pkt));
    if (got < 8 || pkt[0] != 'P' || pkt[1] != 'H' || (pkt[2] != 1 && pkt[2] != 2)) continue;
    if (gadget_known && udp.remoteIP() != gadget_ip) continue;
    if (pkt[2] != channels) {  // new format: start over
      channels = pkt[2];
      ringClear();
      phase = Phase::Idle;
    }
    uint32_t seq;
    memcpy(&seq, pkt + 4, 4);
    size_t len = (got - 8) & ~3;
    if (seq_known) {
      int32_t d = (int32_t)(seq - next_seq);
      if (d < 0 && d > -1000) continue;  // late or twice; far back means the gadget restarted
      if (d > 0 && d <= 8) lost += d;    // lost on the way: carry on (silence in its place would click)
    }
    seq_known = true;
    next_seq = seq + 1;
    ringPut(pkt + 8, len);
    last_packet_ms = millis();
  }
}

// ---------- playback ----------

// The next source frame into f; shift = the current one becomes the previous first. False when the buffer is dry.
static bool nextFrame(int32_t f[2], bool shift = false)
{
  size_t n = channels * 2;
  if (r_fill < n) return false;
  uint8_t b[4];
  ringGet(b, n);
  if (shift) {
    prev_f[0] = cur_f[0];
    prev_f[1] = cur_f[1];
  }
  f[0] = (int16_t)(b[0] | b[1] << 8);
  f[1] = channels == 2 ? (int16_t)(b[2] | b[3] << 8) : f[0];
  return true;
}

static void play()
{
  if (codec < 0) {
    ringClear();
    return;
  }
  const size_t per_ms = RATE / 1000 * channels * 2, target = TARGET_MS * per_ms;
  if (phase == Phase::Idle) {
    if (r_fill >= target) {
      codecSetup();
      codecStartWav();
      nextFrame(prev_f);
      nextFrame(cur_f);
      frac_q = 0;
      phase = Phase::Playing;
      avg_q8 = (int32_t)r_fill << 8;
      Serial.println("playing");
    }
    return;
  }
  if (r_fill == 0 && millis() - last_packet_ms > IDLE_AFTER_MS) {
    codecSetup();  // ends the endless file; the output stays powered and silent
    phase = Phase::Idle;
    Serial.println("quiet");
    return;
  }
  if (phase == Phase::Buffering && r_fill >= target) {
    phase = Phase::Playing;
    avg_q8 = (int32_t)r_fill << 8;
  }
  uint8_t buf[32];
  const int per_chunk = 32 / (channels * 2);
  for (int i = 0; i < 32 && digitalRead(PIN_DREQ); i++) {  // up to 1 KB (~2.5 ms), then the network gets its turn
    memset(buf, 0, sizeof(buf));
    if (phase == Phase::Playing) {
      avg_q8 += (((int32_t)r_fill << 8) - avg_q8) >> 12;  // ~0.7 s average
      int32_t ppm = constrain(((avg_q8 >> 8) - (int32_t)target) * PPM_PER_MS / (int32_t)per_ms, -MAX_PPM, MAX_PPM);
      uint32_t step = 65536 + ppm * 65536 / 1000000;  // above 1.0 takes the source a little faster
      bool dry = false;
      for (int k = 0; k < per_chunk && !dry; k++) {
        while (frac_q >= 65536 && !dry) {
          if (nextFrame(cur_f, true)) frac_q -= 65536;
          else dry = true;
        }
        if (dry) break;
        for (int c = 0; c < channels; c++) {
          int32_t v = prev_f[c] + (int32_t)(((int64_t)(cur_f[c] - prev_f[c]) * frac_q) >> 16);
          put16(buf + (k * channels + c) * 2, (uint16_t)(int16_t)v);
        }
        frac_q += step;
      }
      if (dry) {
        phase = Phase::Buffering;  // ran dry: silence until the buffer is full again
        underruns++;
      }
    }
    sdiWrite(buf, 32);
    wav_bytes += 32;
  }
  if (wav_bytes > 3900000000UL) {  // the header counts to 4 GB (~5.5 h of stereo): start a new file
    codecSetup();
    codecStartWav();
  }
}

// ---------- the rest ----------

static void led()
{
  uint32_t t = millis();
  bool on;
  if (codec < 0) on = t % 1500 < 100 || (t % 1500 > 250 && t % 1500 < 350);
  else if (WiFi.status() != WL_CONNECTED || !gadget_known) on = t % 300 < 150;
  else if (phase == Phase::Playing) on = true;
  else on = t % 2000 < 80;
  digitalWrite(PIN_LED, on ? LOW : HIGH);
}

static void button()
{
  static uint32_t down_ms = 0;
  if (digitalRead(PIN_BOOT)) {
    down_ms = 0;
    return;
  }
  if (!down_ms) down_ms = millis();
  if (millis() - down_ms > 3000) {
    Serial.println("forgetting Wi-Fi");
    digitalWrite(PIN_LED, LOW);
    WiFiManager wm;
    wm.resetSettings();
    prefs.remove("host");
    delay(300);
    ESP.restart();
  }
}

static void wifiSetup()
{
  prefs.begin("rx", false);
  gadget_host = prefs.getString("host", "");
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // many Super Mini boards only keep a link at reduced power (antenna layout)
  WiFiManager wm;
  char host_buf[64];
  strlcpy(host_buf, gadget_host.c_str(), sizeof(host_buf));
  WiFiManagerParameter p_host("gadget", "Gadget address, e.g. phosphor-f8f4.local (empty: found by itself)", host_buf, 63);
  wm.addParameter(&p_host);
  auto save = [&]() {
    gadget_host = p_host.getValue();
    gadget_host.trim();
    prefs.putString("host", gadget_host);
  };
  wm.setSaveConfigCallback(save);
  wm.setSaveParamsCallback(save);
  wm.setAPCallback([](WiFiManager *) { digitalWrite(PIN_LED, LOW); });
  wm.setConnectTimeout(20);
  if (!wm.autoConnect("Phosphor-Receiver")) ESP.restart();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  WiFi.setSleep(false);  // no power saving: a packet comes every few ms
#ifdef OTA_PASSWORD
  ArduinoOTA.setHostname("phosphor-receiver");  // also starts mDNS under that name
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.begin();
#else
  MDNS.begin("phosphor-receiver");
#endif
  udp.begin(PORT);
  Serial.printf("wifi: %s, %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
}

void setup()
{
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  codecBegin();
  wifiSetup();
}

void loop()
{
  button();
  led();
  if (WiFi.status() != WL_CONNECTED) {  // the core reconnects by itself
    if (phase != Phase::Idle && codec >= 0) codecSetup();
    phase = Phase::Idle;
    ringClear();
    delay(20);
    return;
  }
#ifdef OTA_PASSWORD
  ArduinoOTA.handle();
#endif
  discover();
  receive();
  play();
  heartbeat();
  if (millis() - log_ms > 10000) {
    log_ms = millis();
    Serial.printf("fill %u ms, lost %u, underruns %u, %s\n", (unsigned)(r_fill / (RATE / 1000 * channels * 2)), (unsigned)lost,
                  (unsigned)underruns, phase == Phase::Playing ? "playing" : phase == Phase::Buffering ? "buffering" : "quiet");
  }
}
