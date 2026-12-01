#pragma once

// Sound on a receiver box next to a hi-fi speaker (receiver/ in the repo: an ESP32-C3 and a VS1003B codec module whose
// line out goes to the speaker's AUX / Line in). With the setting "sound=receiver" and such a box on the network,
// everything the built-in speaker would play (radio, alarm, beeps) goes there instead, in stereo, and the speaker
// amplifier stays off. Without a box, or with "sound=speaker", the built-in speaker plays as before.
//
// Protocol, UDP port RECEIVER_PORT, advertised by mDNS as _phosphor-pcm._udp:
//   receiver -> gadget, once a second: "PHRX", version 1, status (bit 0: codec found, bit 1: playing), buffer fill %, 0,
//   then (optional) packets it lost and times it ran dry, uint16 little endian each
//   gadget -> receiver, to where the last heartbeat came from: "PH", channels, 0, uint32 sequence number (little
//   endian), then 48 kHz 16-bit little-endian PCM frames, at most RECEIVER_PACKET_PCM bytes. Nothing is sent while the
//   gadget is quiet; a gap in the sequence numbers is a lost packet.

#include <Arduino.h>

constexpr uint16_t RECEIVER_PORT = 5005;
constexpr int RECEIVER_PACKET_PCM = 1440;  // 360 stereo frames, 7.5 ms

enum class ReceiverLink : uint8_t { None, NoCodec, Ok };

void Receiver_Begin();  // starts the link; again does nothing. Not started at all while the setting is "speaker".
// The audio task, with every block of 48 kHz stereo on its way to the speaker. Does nothing unless Receiver_Active().
void Receiver_Push(const int16_t *stereo, int frames);
// The sound goes to the receiver now: the setting asks for it and a box with a working codec was heard lately.
bool Receiver_Active();
ReceiverLink Receiver_Link();
// JSON fields for the state: what the receiver reports (playing, buffer %) and the packets sent and dropped here.
String Receiver_StatusJson();
