#include "Watchdog.h"
#include <Arduino.h>
#include <esp_attr.h>

// Kept in RTC memory, which a software restart leaves alone; the magic tells real data from power-up noise.
#define WHY_MAGIC 0x57A11ED0u
RTC_NOINIT_ATTR static uint32_t why_magic;
RTC_NOINIT_ATTR static char why[40];

void Watchdog_RestartBecause(const char *reason)
{
  strlcpy(why, reason, sizeof(why));
  why_magic = WHY_MAGIC;
  Serial.printf("restarting: %s\n", reason);
  delay(50);
  ESP.restart();
}

const char *Watchdog_LastRestartWhy()
{
  static char last[sizeof(why)] = "";
  static bool taken = false;
  if (!taken) {
    taken = true;
    if (why_magic == WHY_MAGIC && esp_reset_reason() == ESP_RST_SW) {
      memcpy(last, why, sizeof(last));
      last[sizeof(last) - 1] = 0;
    }
    why_magic = 0;
  }
  return last;
}
