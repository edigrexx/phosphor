# Receiver box

Plays the gadget's sound (radio, alarm, beeps) in stereo on a hi-fi speaker, over Wi-Fi. It is a small box next to the
speaker, made of an **ESP32-C3 Super Mini** and a **VS1003B** (or VS1053B) MP3 codec module (the blue "LC Technology"
board). The module's 3.5 mm jack goes to the speaker's AUX / Line in. It is powered from any USB charger.

On the gadget, choose **Settings → Sound → Receiver** (on the screen or at `http://<name>.local/settings`). While the box
is on the network, the built-in speaker stays quiet. When the box is off or unplugged, the built-in speaker plays again
within a few seconds. The alarm always rings on the built-in speaker as well, so it is heard even when the hi-fi speaker
is off or set to another input.

## Wiring

Nine female-female jumper wires; both boards come with pins, so no soldering. On the module's 2x5 header the square
pad is XDCS. Its row is XDCS, XRST, SCK, MISO, 5V, and the other row is XCS, DREQ, MOSI, DGND, 5V. On the Super Mini,
with the USB socket up and the chip facing you, the right row is 5V, G, 3.3, 4, 3, 2, 1, 0, and the left row is
5, 6, 7, 8, 9, 10, 20, 21.

| VS1003B module | ESP32-C3 Super Mini |
|---|---|
| 5V | 5V |
| DGND | G |
| SCK | 4 |
| MISO | 5 |
| MOSI | 6 |
| XCS | 7 |
| XDCS | 10 |
| DREQ | 3 |
| XRST | 1 |

## Flashing and setup

```bash
./build.sh /dev/cu.usbmodemXXXX
```

On first start the box opens the Wi-Fi network **Phosphor-Receiver**. Join it with a phone and pick your Wi-Fi. The
gadget's address can stay empty, because the box finds the gadget on the network by itself. To forget the Wi-Fi, hold
BOOT for 3 seconds.

The blue LED shows the state:

| LED | Meaning |
|---|---|
| Fast blinking | Looking for Wi-Fi or the gadget |
| Short blink every 2 s | Ready, nothing playing |
| On | Playing |
| Double blink | The codec module does not answer; check the wires |

## How it works

The gadget sends the PCM it plays (48 kHz, 16 bit, stereo) as UDP packets. The protocol is described in
`firmware/src/boards/touch349/gadget/Receiver.h`. The box buffers a quarter of a second against Wi-Fi hiccups. It feeds
the sound to the codec as an endless WAV file and evens out the small clock difference between the two boards. The
sound on the speaker lags about 0.3 s behind the gadget.
