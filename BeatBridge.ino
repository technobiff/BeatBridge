// BeatBridge: Bluetooth heart-rate strap -> pulse-per-beat heart-rate input.
// Connects to a Bluetooth heart-rate strap (service 0x180D) and outputs one
// pulse per beat on OUTPUT_PIN, replacing an old 5.3 kHz receiver module
// in a rower, treadmill or bike console.

#include <ArduinoBLE.h>

// ---------------------------------------------------------------- settings --

#define OUTPUT_PIN 2

// Pulse width sent to the rower for each beat, in ms.
const unsigned long PULSE_LEN_MS = 20;

// true:  OUTPUT_PIN goes HIGH for each beat, LOW the rest of the time.
//        Use this when wired directly, and also with an NPN transistor stage
//        (pin HIGH turns the transistor on, which pulls the rower's line low).
// false: OUTPUT_PIN goes LOW for each beat, HIGH the rest of the time.
const bool PULSE_ACTIVE_HIGH = true;

// Only connect to a strap advertising this exact name.
// Set to "" to accept any heart-rate strap in range.
const char* STRAP_NAME = "";  // e.g. "Polar H10 1A2B3C4D"

// Stop pulsing if no heart-rate reading arrives for this long, so the rower
// doesn't show a stale value.
const unsigned long DATA_TIMEOUT_MS = 5000;

// If still "connected" but nothing has arrived for this long, drop the link
// and scan again.
const unsigned long RECONNECT_TIMEOUT_MS = 15000;

// Restart the scan this often while searching.
const unsigned long SCAN_RESTART_MS = 10000;

// Accepted heart-rate range; anything outside it is ignored.
const int BPM_MIN = 30;
const int BPM_MAX = 220;

// Set to 1 to print status to the Serial Monitor (115200 baud).
#define DEBUG 0

// ------------------------------------------------------------------- state --

const char* HR_SERVICE_UUID = "180D";
const char* HR_MEASUREMENT_UUID = "2A37";

#if DEBUG
#define DBG(x) Serial.print(x)
#define DBGLN(x) Serial.println(x)
#else
#define DBG(x)
#define DBGLN(x)
#endif

BLEDevice peripheral;
BLECharacteristic hrChar;
bool isConnected = false;

int bpm = 0;                      // last good reading; kept between updates
unsigned long lastDataMs = 0;     // when that reading arrived
unsigned long connectedAtMs = 0;  // when the link came up
unsigned long lastBeatMs = 0;     // start of the last pulse sent
bool pulseOn = false;
unsigned long scanStartMs = 0;

// ------------------------------------------------------------------ output --

void setOutput(bool beat) {
  bool level = (beat == PULSE_ACTIVE_HIGH);
  digitalWrite(OUTPUT_PIN, level ? HIGH : LOW);
  digitalWrite(LED_BUILTIN, beat ? HIGH : LOW);
}

void stopPulses() {
  pulseOn = false;
  bpm = 0;
  setOutput(false);
}

// ------------------------------------------------------------------- setup --

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(OUTPUT_PIN, OUTPUT);
  setOutput(false);

#if DEBUG
  Serial.begin(115200);
  delay(1500);  // time to open the Serial Monitor; never waits for it
#endif

  delay(500);

  if (!BLE.begin()) {
    DBGLN("BLE.begin() failed");
    // Fast blink forever so a radio failure is visible.
    while (1) {
      digitalWrite(LED_BUILTIN, HIGH);
      delay(100);
      digitalWrite(LED_BUILTIN, LOW);
      delay(100);
    }
  }

  startScan();
}

// -------------------------------------------------------------------- scan --

void startScan() {
  BLE.scanForUuid(HR_SERVICE_UUID);
  scanStartMs = millis();
  digitalWrite(LED_BUILTIN, HIGH);  // LED solid while searching
  DBGLN("Scanning...");
}

// Tries to connect and subscribe; returns true on success.
bool connectTo(BLEDevice& dev) {
  DBG("Connecting to ");
  DBG(dev.localName());
  DBG(" ");
  DBGLN(dev.address());

  if (!dev.connect()) {
    DBGLN("  connect failed");
    return false;
  }
  if (!dev.discoverAttributes()) {
    DBGLN("  discoverAttributes failed");
    dev.disconnect();
    return false;
  }

  BLEService svc = dev.service(HR_SERVICE_UUID);
  if (!svc) {
    DBGLN("  no heart-rate service");
    dev.disconnect();
    return false;
  }

  hrChar = svc.characteristic(HR_MEASUREMENT_UUID);
  if (!hrChar || !hrChar.subscribe()) {
    DBGLN("  subscribe failed");
    dev.disconnect();
    return false;
  }

  DBGLN("  subscribed");
  return true;
}

void searchForStrap() {
  BLEDevice dev = BLE.available();

  if (dev) {
    bool nameOk = (STRAP_NAME[0] == '\0') || (dev.localName() == STRAP_NAME);
    if (!nameOk) {
      DBG("Ignoring ");
      DBGLN(dev.localName());
      return;  // keep scanning
    }

    BLE.stopScan();
    if (connectTo(dev)) {
      peripheral = dev;
      isConnected = true;
      connectedAtMs = millis();
      lastDataMs = 0;
      stopPulses();
      return;
    }
    startScan();  // failed; look again
    return;
  }

  if (millis() - scanStartMs > SCAN_RESTART_MS) {
    startScan();
  }
}

// ----------------------------------------------------------------- readings --

void readHeartRate() {
  if (!hrChar.valueUpdated()) {
    return;
  }

  // Heart Rate Measurement can carry energy and RR-interval fields after the
  // heart rate, so allow for the full notification length.
  uint8_t buf[32];
  int len = hrChar.readValue(buf, sizeof(buf));
  if (len < 2) {
    return;
  }

  uint8_t flags = buf[0];
  int value;
  if (flags & 0x01) {  // 16-bit heart rate
    if (len < 3) {
      return;
    }
    value = buf[1] | (buf[2] << 8);
  } else {             // 8-bit heart rate
    value = buf[1];
  }

  DBG("HR ");
  DBGLN(value);

  if (value >= BPM_MIN && value <= BPM_MAX) {
    bpm = value;
    lastDataMs = millis();
  }
}

// ------------------------------------------------------------------ pulses --

// Non-blocking: called every loop so Bluetooth keeps being serviced.
void updatePulses() {
  unsigned long now = millis();

  if (pulseOn && now - lastBeatMs >= PULSE_LEN_MS) {
    pulseOn = false;
    setOutput(false);
  }

  bool fresh = (lastDataMs != 0) && (now - lastDataMs < DATA_TIMEOUT_MS);
  if (!fresh || bpm == 0) {
    return;
  }

  unsigned long interval = 60000UL / bpm;
  if (!pulseOn && now - lastBeatMs >= interval) {
    lastBeatMs = now;
    pulseOn = true;
    setOutput(true);
  }
}

// -------------------------------------------------------------------- loop --

void loop() {
  if (!isConnected) {
    searchForStrap();
    return;
  }

  if (!peripheral.connected()) {
    DBGLN("Strap disconnected");
    isConnected = false;
    stopPulses();
    startScan();
    return;
  }

  readHeartRate();
  updatePulses();

  // Connected but silent for too long: drop it and start over.
  unsigned long since = (lastDataMs != 0) ? lastDataMs : connectedAtMs;
  if (millis() - since > RECONNECT_TIMEOUT_MS) {
    DBGLN("No data, reconnecting");
    peripheral.disconnect();
    isConnected = false;
    stopPulses();
    startScan();
  }
}
