# BeatBridge

**Bluetooth heart-rate strap → old-school pulse-per-beat heart-rate input.**

Plenty of rowers, treadmills and bikes from before Bluetooth read your heart rate from a 5.3 kHz chest strap, through a small receiver module inside the console. Those straps and receivers are getting hard to find. BeatBridge replaces the receiver with an Arduino Nano 33 BLE. It connects to a modern Bluetooth heart-rate strap or armband and sends the console one pulse per beat, the same signal the original receiver produced.

It was built for an Infiniti R9 rower, but any console that takes a pulse-per-beat receiver should work.

## How it works

1. Scans for any device advertising the standard Bluetooth **Heart Rate service (0x180D)** and subscribes to its **Heart Rate Measurement (0x2A37)** notifications.
2. Keeps the latest valid reading (30–220 bpm) and outputs evenly spaced pulses at that rate on pin D2: one 20 ms high pulse per beat.
3. Stops pulsing 5 s after the last valid reading, so the console doesn't show a stale number.
4. Reconnects by itself if the strap drops out. It also reconnects if the link stays up but no data arrives for 15 s.

Pulse timing uses `millis()` instead of `delay()`, so the Bluetooth link is serviced continuously between beats.

## Hardware

- Arduino **Nano 33 BLE** or **Nano 33 BLE Rev2**. Other boards supported by ArduinoBLE should work with little or no change.
- Any heart-rate strap or armband that uses the standard Bluetooth LE Heart Rate service.
- A 1 kΩ resistor.

## Wiring

![Wiring diagram: Nano 33 BLE pin D2 goes through a 1 kΩ resistor to the console's heart-rate signal pin, GND goes to console GND, the console's VCC pin is left unconnected, and the Nano is powered from USB](docs/wiring.svg)

| Nano 33 BLE | Console's receiver connector |
|---|---|
| D2 → 1 kΩ resistor → | Heart-rate signal (receiver OUT) |
| GND | GND |

Power the Nano from its own USB supply. Don't run it from the receiver's supply pin: that pin is sized for a module drawing well under a milliamp.

> **Check the voltage first.** The Nano 33 BLE's pins are 3.3 V and **not 5 V tolerant**. Typical 5.3 kHz receiver modules run at about 3 V and output an active-high pulse of about 20 ms, so 3.3 V is usually the right level. Unplug the old receiver and measure the console's supply pin to confirm.
>
> If your console expects 5 V logic, add a 74AHCT1G125 buffer powered from 5 V, or an NPN transistor stage with a pull-up to 5 V. With an NPN stage, set `PULSE_ACTIVE_HIGH` to match the polarity the console expects.

## Settings

All settings are at the top of [`BeatBridge.ino`](BeatBridge.ino).

| Setting | Default | What it does |
|---|---|---|
| `OUTPUT_PIN` | `2` | Pin that sends the beat pulses |
| `PULSE_LEN_MS` | `20` | Pulse width for each beat, in ms |
| `PULSE_ACTIVE_HIGH` | `true` | `true`: pin goes high on each beat. `false`: pin goes low |
| `STRAP_NAME` | `""` | Connect only to a strap with this exact advertised name. `""` accepts any strap |
| `DATA_TIMEOUT_MS` | `5000` | Stop pulsing after this long without a valid reading |
| `RECONNECT_TIMEOUT_MS` | `15000` | Drop and rescan if the link is up but silent this long |
| `BPM_MIN` / `BPM_MAX` | `30` / `220` | Readings outside this range are ignored |
| `DEBUG` | `0` | Set to `1` to print status to the Serial Monitor at 115200 baud |

In a busy gym, set `STRAP_NAME` so BeatBridge doesn't pair with someone else's strap. With `DEBUG` set to `1`, it prints the names of the straps it finds.

## Status LED

| LED | Meaning |
|---|---|
| Solid | Searching for a strap |
| Blinks with each beat | Connected and sending pulses |
| Fast blink | The Bluetooth radio failed to start |

## Building

You need the **Arduino Mbed OS Nano Boards** package (`arduino:mbed_nano`) and the **ArduinoBLE** library. Tested with mbed_nano 4.6.0 and ArduinoBLE 2.1.1.

Arduino IDE: open `BeatBridge/BeatBridge.ino`, select **Arduino Nano 33 BLE**, then upload.

arduino-cli:

```bash
arduino-cli core install arduino:mbed_nano
arduino-cli lib install ArduinoBLE
arduino-cli compile --fqbn arduino:mbed_nano:nano33ble BeatBridge
arduino-cli upload --fqbn arduino:mbed_nano:nano33ble -p /dev/cu.usbmodem101 BeatBridge
```

Replace the port with your board's port; `arduino-cli board list` shows it. If the port keeps disappearing, double-tap the reset button so the board waits in its bootloader, then upload.

## Status

Builds and runs on a Nano 33 BLE Rev2. Testing on the rower is in progress.

## License

Public domain under [The Unlicense](LICENSE). Use, copy, modify, sell or redistribute it for any purpose, with no conditions and no attribution needed.
