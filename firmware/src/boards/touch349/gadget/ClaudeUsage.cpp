#ifdef BOARD_TOUCH349

#include "ClaudeUsage.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <freertos/idf_additions.h>
#include <time.h>
#include "Settings.h"

#define FAST_MS 5000
#define SLOW_MS 60000

static SemaphoreHandle_t mx = nullptr;
static TaskHandle_t task = nullptr;
static ClaudeUsage cur;
static String url;                // under mx: the task reads it, the main loop sets it
static int32_t skew = 0;          // relay clock minus ours, s
static uint32_t got_ms = 0;       // when cur.now was read
static volatile bool fast = false;

// Dollars from the relay's extra usage numbers, which the account gives in cents.
static float dollars(JsonVariant v) { return v.isNull() ? -1 : v.as<float>() / 100.0f; }

static void worker(void *)
{
  for (;;) {
    String u;
    xSemaphoreTake(mx, portMAX_DELAY);
    u = url;
    xSemaphoreGive(mx);
    if (u.length() && WiFi.status() == WL_CONNECTED) {
      WiFiClient tcp;
      HTTPClient http;
      http.setConnectTimeout(3000);
      http.setTimeout(3000);
      int code = -1;
      String body;
      if (http.begin(tcp, u + "/usage")) {
        code = http.GET();
        if (code == 200) body = http.getString();
        http.end();
      }
      JsonDocument doc;
      bool ok = code == 200 && !deserializeJson(doc, body);
      xSemaphoreTake(mx, portMAX_DELAY);
      if (ok) {
        cur.link = ClaudeUsage::Link::Ok;
        cur.count = 0;
        for (JsonObject w : doc["windows"].as<JsonArray>()) {
          if (cur.count >= CLAUDE_WINDOWS) break;
          ClaudeWindow &c = cur.windows[cur.count++];
          strlcpy(c.label, w["label"] | "", sizeof(c.label));
          c.pct = w["used_percentage"] | 0.0f;
          c.resets_at = w["resets_at"] | 0;
          c.length_s = w["length_s"] | 0;
        }
        JsonObject ex = doc["extra"];
        cur.extra_on = ex["enabled"] | false;
        cur.extra_used = dollars(ex["used"]);
        cur.extra_limit = dollars(ex["limit"]);
        cur.poll_on = doc["poll"]["enabled"] | false;
        cur.poll_ok = doc["poll"]["ok"] | false;
        cur.updated_at = doc["updated_at"] | 0;
        strlcpy(cur.source, doc["source"] | "", sizeof(cur.source));
        uint32_t server_now = doc["now"] | 0;
        time_t mine = time(nullptr);
        skew = mine > 1700000000 ? (int32_t)(server_now - mine) : 0;  // our clock may not be set yet
        cur.now = server_now;
        got_ms = millis();
      } else {
        cur.link = ClaudeUsage::Link::NoServer;
      }
      xSemaphoreGive(mx);
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(fast ? FAST_MS : SLOW_MS));
  }
}

void ClaudeUsage_Begin()
{
  mx = xSemaphoreCreateMutex();
  url = settings::claudeUrl();
  cur.link = url.length() ? ClaudeUsage::Link::NoServer : ClaudeUsage::Link::NoUrl;
  // stack in PSRAM: this task never touches flash
  xTaskCreatePinnedToCoreWithCaps(worker, "claude", 8192, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void ClaudeUsage_Tick()
{
  static uint32_t seen = 0;
  if (!mx || settings::version() == seen) return;
  seen = settings::version();
  String u = settings::claudeUrl();
  while (u.endsWith("/")) u.remove(u.length() - 1);
  xSemaphoreTake(mx, portMAX_DELAY);
  bool changed = u != url;
  url = u;
  if (changed) cur = ClaudeUsage(), cur.link = u.length() ? ClaudeUsage::Link::NoServer : ClaudeUsage::Link::NoUrl;
  xSemaphoreGive(mx);
  if (changed && task) xTaskNotifyGive(task);
}

void ClaudeUsage_Fast(bool on)
{
  if (on && !fast && task) xTaskNotifyGive(task);  // back on screen: read now
  fast = on;
}

ClaudeUsage ClaudeUsage_Get()
{
  ClaudeUsage u;
  if (!mx) return u;
  xSemaphoreTake(mx, portMAX_DELAY);
  u = cur;
  int32_t sk = skew;
  uint32_t at = got_ms;
  xSemaphoreGive(mx);
  time_t mine = time(nullptr);
  u.now = mine > 1700000000 ? (uint32_t)(mine + sk) : u.now + (millis() - at) / 1000;
  return u;
}

#endif
