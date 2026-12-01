#ifdef BOARD_TOUCH349

#include "Receiver.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <freertos/ringbuf.h>
#include "Settings.h"

#define ALIVE_MS 3500         // a receiver counts as there this long after its last heartbeat
#define RING_BYTES 65536      // ~0.34 s of stereo between the audio task and the sender, in PSRAM
#define FLUSH_AFTER_MS 10     // a part-filled packet goes out when no more sound came for this long
// The audio task makes sound in bursts (a whole DMA buffer at the start, an MP3 frame at a time after that), and the
// receiver's UDP queue holds only 6 packets: packets go out at 1.1x real time with at most BURST_BYTES at once.
#define PACE_BYTES_PER_US (48000 * 4 * 1.1f / 1e6f)
#define BURST_BYTES (2 * RECEIVER_PACKET_PCM)

static RingbufHandle_t ring = nullptr;
static volatile uint32_t heard_ms = 0;
static volatile uint8_t rx_status = 0, rx_fill = 0;
static volatile uint16_t rx_lost = 0, rx_underruns = 0;  // as the receiver counts them
static volatile uint32_t pushed = 0, dropped = 0, sent = 0, retries = 0, lost = 0;

ReceiverLink Receiver_Link()
{
  if (!heard_ms || millis() - heard_ms > ALIVE_MS) return ReceiverLink::None;
  return (rx_status & 1) ? ReceiverLink::Ok : ReceiverLink::NoCodec;
}

bool Receiver_Active() { return ring && settings::receiverOut() && Receiver_Link() == ReceiverLink::Ok; }

void Receiver_Push(const int16_t *stereo, int frames)
{
  if (frames <= 0 || !Receiver_Active()) return;
  if (xRingbufferSend(ring, stereo, frames * 4, 0) == pdTRUE) pushed = pushed + 1;
  else dropped = dropped + 1;  // no room (the network is stuck): the block is dropped
}

String Receiver_StatusJson()
{
  char b[260];
  snprintf(b, sizeof(b), "\"receiver_playing\":%s,\"receiver_fill\":%u,\"receiver_blocks\":%u,\"receiver_dropped\":%u,\"receiver_sent\":%u,\"receiver_retries\":%u,\"receiver_lost\":%u,\"receiver_rx_lost\":%u,\"receiver_underruns\":%u",
           (rx_status & 2) ? "true" : "false", rx_fill, (unsigned)pushed, (unsigned)dropped, (unsigned)sent, (unsigned)retries, (unsigned)lost, rx_lost, rx_underruns);
  return b;
}

// Listens for heartbeats and sends the queued sound to whoever sent the last one.
static void senderTask(void *)
{
  WiFiUDP udp;
  bool open = false;
  IPAddress peer;
  uint16_t peer_port = 0;
  static uint8_t pkt[8 + RECEIVER_PACKET_PCM];
  size_t fill = 0;
  uint32_t seq = 0;
  float credit = BURST_BYTES;
  uint32_t credit_us = micros();
  bool awake = false;  // Wi-Fi power saving off
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if (open) udp.stop();
      open = false;
      heard_ms = 0;
      delay(500);
      continue;
    }
    if (!open && !(open = udp.begin(RECEIVER_PORT))) {
      delay(1000);
      continue;
    }

    while (udp.parsePacket() > 0) {
      uint8_t hb[16];
      int got = udp.read(hb, sizeof(hb));
      if (got >= 7 && !memcmp(hb, "PHRX", 4) && hb[4] == 1) {
        if (udp.remoteIP() != peer || udp.remotePort() != peer_port) {
          Serial.printf("receiver: heard %s:%u, codec %s\n", udp.remoteIP().toString().c_str(), udp.remotePort(), (hb[5] & 1) ? "ok" : "missing");
        }
        peer = udp.remoteIP();
        peer_port = udp.remotePort();
        rx_status = hb[5];
        rx_fill = hb[6];
        if (got >= 12) {
          rx_lost = hb[8] | hb[9] << 8;
          rx_underruns = hb[10] | hb[11] << 8;
        }
        heard_ms = millis();
      }
    }

    bool stalled = false;
    if (fill < RECEIVER_PACKET_PCM) {
      size_t got = 0;
      uint8_t *p = (uint8_t *)xRingbufferReceiveUpTo(ring, &got, pdMS_TO_TICKS(FLUSH_AFTER_MS), RECEIVER_PACKET_PCM - fill);
      if (p) {
        memcpy(pkt + 8 + fill, p, got);
        fill += got;
        vRingbufferReturnItem(ring, p);
      } else {
        stalled = true;
      }
    }
    // Modem sleep (the default) holds outgoing packets until the radio wakes: the 8 send buffers fill up and packets
    // get lost. It stays off while a receiver plays and comes back once it has been quiet for a while.
    static uint32_t active_ms = 0;
    bool active = Receiver_Active();
    if (active) active_ms = millis();
    if (active != awake && (active || millis() - active_ms > 10000)) {
      WiFi.setSleep(!active);
      awake = active;
    }
    if (!active) {
      fill = 0;  // left over from before the receiver went away
      continue;
    }
    uint32_t now = micros();
    credit = min(credit + (now - credit_us) * PACE_BYTES_PER_US, (float)BURST_BYTES);
    credit_us = now;
    if (fill == RECEIVER_PACKET_PCM || (fill && stalled)) {
      if (credit < fill) {
        delay(1);  // ahead of real time: wait for the pace
        continue;
      }
      credit -= fill;
      pkt[0] = 'P';
      pkt[1] = 'H';
      pkt[2] = 2;
      pkt[3] = 0;
      memcpy(pkt + 4, &seq, 4);  // the ESP32 is little endian
      udp.beginPacket(peer, peer_port);
      udp.write(pkt, 8 + fill);
      bool ok = false;
      for (int tries = 0; tries < 8 && !(ok = udp.endPacket()); tries++) {
        retries = retries + 1;
        delay(2);  // Wi-Fi send queue full (ENOMEM): endPacket keeps the packet, so it simply goes again
      }
      if (ok) sent = sent + 1;
      else lost = lost + 1;
      seq++;
      fill = 0;
    }
  }
}

void Receiver_Begin()
{
  if (ring) return;  // already running
  ring = xRingbufferCreateWithCaps(RING_BYTES, RINGBUF_TYPE_BYTEBUF, MALLOC_CAP_SPIRAM);
  if (!ring) {
    Serial.println("receiver: no memory for the ring");
    return;
  }
  xTaskCreatePinnedToCore(senderTask, "receiver", 4096, nullptr, 2, nullptr, 1);
}

#endif
