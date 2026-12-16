// Rumsnod för hotellrum: dörrkontakt, rörelsesensor (PIR) och temperatur (NTC).
// Händelser buffras lokalt och skickas i batchar till ingest-servern. Vid nätverksfel
// ligger de kvar i bufferten och skickas om med exponentiell väntetid.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "Backoff.h"
#include "Debouncer.h"
#include "Event.h"
#include "Occupancy.h"
#include "Payload.h"
#include "RingBuffer.h"
#include "config.h"  // WIFI_SSID, WIFI_PASS, INGEST_URL, NODE_ID (se config.example.h)

using namespace rumsnod;

constexpr uint8_t PIN_DOOR = 27;  // reed-kontakt mot GND, intern pull-up: HIGH = öppen
constexpr uint8_t PIN_PIR = 26;
constexpr uint8_t PIN_NTC = 34;   // spänningsdelare 10k/NTC 10k
constexpr uint8_t PIN_LED = 2;
constexpr const char* FW = "0.1.0";

Debouncer door(50, true);
Debouncer pir(200);
OccupancyTracker occupancy(600);
RingBuffer<Event, 256> queue;
Backoff backoff(1000, 60000);
uint32_t seq = 0;
uint32_t nextSendAt = 0;
uint32_t nextTempAt = 0;

uint32_t nowS() { return millis() / 1000; }

void record(EventType t, int16_t v = 0) { queue.push(Event{++seq, nowS(), t, v}); }

int16_t readTenthsC() {
    // Beta-ekvationen för en 10k NTC (B=3950). Ger tiondels grader.
    float raw = analogRead(PIN_NTC);
    if (raw <= 0 || raw >= 4095) return INT16_MIN;
    float r = 10000.0f * raw / (4095.0f - raw);
    float k = 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3950.0f);
    return static_cast<int16_t>(lroundf((k - 273.15f) * 10.0f));
}

bool sendBatch() {
    static Event batch[32];
    static char body[32 * 64 + 128];
    size_t n = queue.peek(batch, 32);
    if (n == 0) return true;
    size_t len = encodeBatch(NODE_ID, FW, queue.dropped(), batch, n, body, sizeof body);
    if (len == 0) return false;

    HTTPClient http;
    http.begin(INGEST_URL);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(reinterpret_cast<uint8_t*>(body), len);
    http.end();
    if (code == 200 || code == 201) {
        queue.drop(n);  // tas bort först när servern har kvitterat
        queue.clearDropped();
        return true;
    }
    Serial.printf("ingest svarade %d, %u händelser väntar\n", code, static_cast<unsigned>(queue.size()));
    return false;
}

void setup() {
    Serial.begin(115200);
    pinMode(PIN_DOOR, INPUT_PULLUP);
    pinMode(PIN_PIR, INPUT);
    pinMode(PIN_LED, OUTPUT);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);  // återansluter av sig själv
}

void loop() {
    uint32_t ms = millis();

    switch (door.update(digitalRead(PIN_DOOR) == HIGH, ms)) {
        case Debouncer::Edge::Rising: record(EventType::DoorOpen); break;
        case Debouncer::Edge::Falling:
            record(EventType::DoorClose);
            occupancy.onDoorClosed(nowS());
            break;
        default: break;
    }

    OccupancyTracker::Change change = OccupancyTracker::Change::None;
    if (pir.update(digitalRead(PIN_PIR) == HIGH, ms) == Debouncer::Edge::Rising) {
        record(EventType::Motion);
        change = occupancy.onMotion(nowS());
    } else {
        change = occupancy.tick(nowS());
    }
    if (change == OccupancyTracker::Change::BecameOccupied) record(EventType::Occupied);
    if (change == OccupancyTracker::Change::BecameVacant) record(EventType::Vacant);
    digitalWrite(PIN_LED, occupancy.state() == OccupancyTracker::State::Occupied);

    if (static_cast<int32_t>(ms - nextTempAt) >= 0) {
        int16_t t = readTenthsC();
        if (t != INT16_MIN) record(EventType::Temperature, t);
        nextTempAt = ms + 60000;
    }

    if (WiFi.status() == WL_CONNECTED && !queue.empty() && static_cast<int32_t>(ms - nextSendAt) >= 0) {
        if (sendBatch()) {
            backoff.reset();
            nextSendAt = ms + 2000;
        } else {
            nextSendAt = ms + backoff.nextDelayMs(static_cast<float>(esp_random() % 100) / 100.0f);
        }
    }
    delay(5);
}
