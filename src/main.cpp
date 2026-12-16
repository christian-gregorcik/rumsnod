// Rumsnod: room sensor node for hotels.
//
// Reads a door contact, a PIR sensor and an NTC thermistor, works out whether
// the room is occupied, and posts events in batches to the ingest server.
// Events wait in RAM while the network is down and are only removed once the
// server has acknowledged them.

#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_task_wdt.h>

#include "Backoff.h"
#include "Debouncer.h"
#include "Event.h"
#include "Occupancy.h"
#include "Payload.h"
#include "RingBuffer.h"
#include "Thermistor.h"
#include "Uptime.h"
#include "config.h"  // see config.example.h

using namespace rumsnod;

namespace {

constexpr uint8_t kPinDoor = 27;  // reed switch to GND, internal pull-up: HIGH = open
constexpr uint8_t kPinPir = 26;
constexpr uint8_t kPinNtc = 34;   // ADC1, so it keeps working while Wi-Fi is on
constexpr uint8_t kPinLed = 2;

constexpr const char* kFirmware = "0.2.0";
constexpr uint32_t kPirWarmupMs = 60000;  // HC-SR501 fires at random while it settles
constexpr uint32_t kTempIntervalMs = 60000;
constexpr uint32_t kSendIntervalMs = 2000;
constexpr uint32_t kHttpTimeoutMs = 5000;
constexpr uint32_t kWatchdogS = 30;
constexpr size_t kBatchMax = 32;

Debouncer door(50, true);
Debouncer pir(200);
OccupancyTracker occupancy(600);
RingBuffer<Event, 256> queue;
Backoff backoff(1000, 60000);
Uptime uptime;
WiFiClientSecure tls;

uint32_t bootCount = 0;
uint32_t seq = 0;
uint32_t nextSendAt = 0;
uint32_t nextTempAt = 0;

void record(EventType type, int16_t value = 0) {
    queue.push(Event{++seq, uptime.seconds(millis()), type, value});
}

// The boot counter lives in flash so (boot, seq) stays unique across restarts.
uint32_t nextBootCount() {
    Preferences prefs;
    prefs.begin("rumsnod", false);
    uint32_t n = prefs.getUInt("boot", 0) + 1;
    prefs.putUInt("boot", n);
    prefs.end();
    return n;
}

int16_t readTemperature() {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) sum += analogRead(kPinNtc);
    return thermistorTenthsC(sum / 16);
}

void startWatchdog() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_config_t cfg = {kWatchdogS * 1000, 0, true};
    esp_task_wdt_reconfigure(&cfg);
#else
    esp_task_wdt_init(kWatchdogS, true);
#endif
    esp_task_wdt_add(nullptr);
}

bool sendBatch() {
    static Event batch[kBatchMax];
    static char body[kBatchMax * 72 + 160];

    size_t n = queue.peek(batch, kBatchMax);
    if (n == 0) return true;

    BatchHeader header{NODE_ID, kFirmware, bootCount, uptime.seconds(millis()), queue.dropped()};
    size_t len = encodeBatch(header, batch, n, body, sizeof body);
    if (len == 0) return false;

    HTTPClient http;
    http.setTimeout(kHttpTimeoutMs);
    if (!http.begin(tls, INGEST_URL)) return false;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", "Bearer " NODE_KEY);
    int code = http.POST(reinterpret_cast<uint8_t*>(body), len);
    http.end();

    if (code == 200) {
        queue.drop(n);
        queue.clearDropped();
        return true;
    }
    // 4xx other than 429 will not fix itself by retrying (bad key, bad data).
    // Keep the events anyway; the buffer caps memory and the server logs the error.
    Serial.printf("ingest returned %d, %u events waiting\n", code, static_cast<unsigned>(queue.size()));
    return false;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    pinMode(kPinDoor, INPUT_PULLUP);
    pinMode(kPinPir, INPUT);
    pinMode(kPinLed, OUTPUT);
    analogReadResolution(12);

    bootCount = nextBootCount();
    tls.setCACert(INGEST_CA_PEM);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    startWatchdog();
    Serial.printf("rumsnod %s, node %s, boot %lu\n", kFirmware, NODE_ID, static_cast<unsigned long>(bootCount));
}

void loop() {
    esp_task_wdt_reset();
    uint32_t ms = millis();
    uint64_t upMs = uptime.update(ms);
    uint32_t nowS = static_cast<uint32_t>(upMs / 1000);

    switch (door.update(digitalRead(kPinDoor) == HIGH, ms)) {
        case Debouncer::Edge::Rising:
            record(EventType::DoorOpen);
            break;
        case Debouncer::Edge::Falling:
            record(EventType::DoorClose);
            occupancy.onDoorClosed(nowS);
            break;
        default:
            break;
    }

    OccupancyTracker::Change change = occupancy.tick(nowS);
    bool motion = pir.update(digitalRead(kPinPir) == HIGH, ms) == Debouncer::Edge::Rising;
    if (motion && upMs >= kPirWarmupMs) {  // upMs, so this does not re-arm when millis() wraps
        record(EventType::Motion);
        change = occupancy.onMotion();
    }
    if (change == OccupancyTracker::Change::BecameOccupied) record(EventType::Occupied);
    if (change == OccupancyTracker::Change::BecameVacant) record(EventType::Vacant);
    digitalWrite(kPinLed, occupancy.state() == OccupancyTracker::State::Occupied);

    if (static_cast<int32_t>(ms - nextTempAt) >= 0) {
        int16_t t = readTemperature();
        if (t != kInvalidTemperature) record(EventType::Temperature, t);
        nextTempAt = ms + kTempIntervalMs;
    }

    if (WiFi.status() == WL_CONNECTED && !queue.empty() && static_cast<int32_t>(ms - nextSendAt) >= 0) {
        if (sendBatch()) {
            backoff.reset();
            nextSendAt = millis() + kSendIntervalMs;
        } else {
            nextSendAt = millis() + backoff.nextDelayMs(static_cast<float>(esp_random() % 1000) / 1000.0f);
        }
    }
    delay(5);
}
