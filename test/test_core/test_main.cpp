#include <string.h>
#include <unity.h>

#include "Backoff.h"
#include "Debouncer.h"
#include "Occupancy.h"
#include "Payload.h"
#include "RingBuffer.h"
#include "Thermistor.h"
#include "Uptime.h"

using namespace rumsnod;

void setUp() {}
void tearDown() {}

// Debouncer

void test_debounce_ignores_bounces() {
    Debouncer d(50);
    TEST_ASSERT_TRUE(d.update(true, 0) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.update(false, 10) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.update(true, 20) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.update(true, 60) == Debouncer::Edge::None);  // only stable for 40 ms
    TEST_ASSERT_TRUE(d.update(true, 70) == Debouncer::Edge::Rising);
    TEST_ASSERT_TRUE(d.update(true, 200) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.state());
}

void test_debounce_reports_falling_edge() {
    Debouncer d(50, true);
    d.update(false, 1000);
    TEST_ASSERT_TRUE(d.update(false, 1050) == Debouncer::Edge::Falling);
    TEST_ASSERT_FALSE(d.state());
}

void test_debounce_across_millis_wrap() {
    Debouncer d(50);
    uint32_t t = 0xFFFFFFF0u;
    d.update(true, t);
    TEST_ASSERT_TRUE(d.update(true, t + 60) == Debouncer::Edge::Rising);
}

// Uptime

void test_uptime_keeps_counting_past_wrap() {
    Uptime u;
    TEST_ASSERT_EQUAL_UINT32(4294967, u.seconds(0xFFFFFFFFu));
    TEST_ASSERT_EQUAL_UINT32(4294967, u.seconds(500));  // 2^32 + 500 ms
    TEST_ASSERT_EQUAL_UINT32(4294968, u.seconds(1000));
}

void test_occupancy_timer_survives_wrap() {
    // Door closes just before millis() wraps; the room must not turn vacant early.
    Uptime u;
    OccupancyTracker o(600);
    o.onMotion();
    o.onDoorClosed(u.seconds(0xFFFFF000u));
    TEST_ASSERT_TRUE(o.tick(u.seconds(20000)) == OccupancyTracker::Change::None);
    TEST_ASSERT_TRUE(o.tick(u.seconds(700000)) == OccupancyTracker::Change::BecameVacant);
}

// RingBuffer

void test_ring_overwrites_oldest_and_counts_drops() {
    RingBuffer<int, 3> rb;
    for (int i = 1; i <= 5; ++i) rb.push(i);
    int out[3];
    TEST_ASSERT_EQUAL_UINT(3, rb.peek(out, 3));
    TEST_ASSERT_EQUAL_INT(3, out[0]);
    TEST_ASSERT_EQUAL_INT(5, out[2]);
    TEST_ASSERT_EQUAL_UINT32(2, rb.dropped());
}

void test_ring_peek_keeps_items_until_drop() {
    RingBuffer<int, 4> rb;
    rb.push(1);
    rb.push(2);
    rb.push(3);
    int out[4];
    rb.peek(out, 2);
    TEST_ASSERT_EQUAL_UINT(3, rb.size());
    rb.drop(2);
    TEST_ASSERT_EQUAL_UINT(1, rb.size());
    rb.peek(out, 4);
    TEST_ASSERT_EQUAL_INT(3, out[0]);
    rb.drop(10);
    TEST_ASSERT_TRUE(rb.empty());
}

void test_ring_wraps_many_times() {
    RingBuffer<int, 4> rb;
    int out[4];
    for (int i = 0; i < 1000; ++i) {
        rb.push(i);
        if (i % 3 == 0) rb.drop(1);
    }
    size_t n = rb.peek(out, 4);
    TEST_ASSERT_EQUAL_UINT(rb.size(), n);
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_INT(999, out[n - 1]);
    for (size_t i = 1; i < n; ++i) TEST_ASSERT_EQUAL_INT(out[i - 1] + 1, out[i]);
}

// Occupancy

void test_door_close_then_motion_is_occupied() {
    OccupancyTracker o(600);
    o.onDoorClosed(100);
    TEST_ASSERT_TRUE(o.onMotion() == OccupancyTracker::Change::BecameOccupied);
    TEST_ASSERT_TRUE(o.tick(2000) == OccupancyTracker::Change::None);
}

void test_door_close_without_motion_is_vacant() {
    OccupancyTracker o(600);
    o.onMotion();
    o.onDoorClosed(100);
    TEST_ASSERT_TRUE(o.tick(699) == OccupancyTracker::Change::None);
    TEST_ASSERT_TRUE(o.tick(700) == OccupancyTracker::Change::BecameVacant);
    TEST_ASSERT_TRUE(o.state() == OccupancyTracker::State::Vacant);
    TEST_ASSERT_TRUE(o.tick(5000) == OccupancyTracker::Change::None);
}

void test_reentering_resets_the_vacancy_timer() {
    OccupancyTracker o(600);
    o.onMotion();
    o.onDoorClosed(100);
    o.onDoorClosed(500);  // someone came back and closed the door again
    TEST_ASSERT_TRUE(o.tick(800) == OccupancyTracker::Change::None);
    TEST_ASSERT_TRUE(o.tick(1100) == OccupancyTracker::Change::BecameVacant);
}

void test_repeated_motion_reports_once() {
    OccupancyTracker o;
    TEST_ASSERT_TRUE(o.onMotion() == OccupancyTracker::Change::BecameOccupied);
    TEST_ASSERT_TRUE(o.onMotion() == OccupancyTracker::Change::None);
}

// Backoff

void test_backoff_doubles_and_caps() {
    Backoff b(1000, 30000);
    TEST_ASSERT_EQUAL_UINT32(1000, b.nextDelayMs());
    TEST_ASSERT_EQUAL_UINT32(2000, b.nextDelayMs());
    TEST_ASSERT_EQUAL_UINT32(4000, b.nextDelayMs());
    for (int i = 0; i < 40; ++i) b.nextDelayMs();
    TEST_ASSERT_EQUAL_UINT32(30000, b.nextDelayMs());
    b.reset();
    TEST_ASSERT_EQUAL_UINT32(1000, b.nextDelayMs());
}

void test_backoff_jitter_is_clamped() {
    Backoff b(1000, 30000);
    TEST_ASSERT_EQUAL_UINT32(500, b.nextDelayMs(1.0f));
    TEST_ASSERT_EQUAL_UINT32(2000, b.nextDelayMs(-3.0f));
}

// Thermistor

void test_thermistor_midpoint_is_25c() {
    TEST_ASSERT_INT_WITHIN(1, 250, thermistorTenthsC(2048));
}

void test_thermistor_warmer_reads_lower() {
    TEST_ASSERT_TRUE(thermistorTenthsC(1500) > thermistorTenthsC(2500));
}

void test_thermistor_rejects_open_and_short() {
    TEST_ASSERT_EQUAL_INT16(kInvalidTemperature, thermistorTenthsC(0));
    TEST_ASSERT_EQUAL_INT16(kInvalidTemperature, thermistorTenthsC(4095));
}

// Payload

void test_payload_exact_json() {
    Event ev[2] = {{1, 12, EventType::DoorOpen, 0}, {2, 13, EventType::Temperature, 215}};
    BatchHeader h{"rum-412", "0.2.0", 7, 15, 3};
    char buf[256];
    size_t n = encodeBatch(h, ev, 2, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(
        "{\"node\":\"rum-412\",\"fw\":\"0.2.0\",\"boot\":7,\"now\":15,\"dropped\":3,\"events\":["
        "{\"seq\":1,\"t\":12,\"type\":\"door_open\",\"v\":0},"
        "{\"seq\":2,\"t\":13,\"type\":\"temperature\",\"v\":215}]}",
        buf);
    TEST_ASSERT_EQUAL_UINT(strlen(buf), n);
}

void test_payload_negative_temperature() {
    Event ev[1] = {{1, 1, EventType::Temperature, -55}};
    BatchHeader h{"rum-1", "0.2.0", 1, 1, 0};
    char buf[160];
    TEST_ASSERT_TRUE(encodeBatch(h, ev, 1, buf, sizeof buf) > 0);
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"v\":-55"));
}

void test_payload_too_small_buffer_writes_nothing() {
    Event ev[1] = {{1, 1, EventType::Motion, 0}};
    BatchHeader h{"rum-1", "0.2.0", 1, 1, 0};
    char buf[60];
    TEST_ASSERT_EQUAL_UINT(0, encodeBatch(h, ev, 1, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_payload_rejects_unsafe_tokens() {
    char buf[200];
    BatchHeader bad{"rum\"412", "0.2.0", 1, 1, 0};
    TEST_ASSERT_EQUAL_UINT(0, encodeBatch(bad, nullptr, 0, buf, sizeof buf));
    BatchHeader badFw{"rum-1", "1.0\"}", 1, 1, 0};
    TEST_ASSERT_EQUAL_UINT(0, encodeBatch(badFw, nullptr, 0, buf, sizeof buf));
    TEST_ASSERT_FALSE(isSafeToken(""));
    TEST_ASSERT_FALSE(isSafeToken("abcdefghijklmnopqrstuvwxyz0123456"));  // 33 chars
    TEST_ASSERT_TRUE(isSafeToken("rum-412"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_debounce_ignores_bounces);
    RUN_TEST(test_debounce_reports_falling_edge);
    RUN_TEST(test_debounce_across_millis_wrap);
    RUN_TEST(test_uptime_keeps_counting_past_wrap);
    RUN_TEST(test_occupancy_timer_survives_wrap);
    RUN_TEST(test_ring_overwrites_oldest_and_counts_drops);
    RUN_TEST(test_ring_peek_keeps_items_until_drop);
    RUN_TEST(test_ring_wraps_many_times);
    RUN_TEST(test_door_close_then_motion_is_occupied);
    RUN_TEST(test_door_close_without_motion_is_vacant);
    RUN_TEST(test_reentering_resets_the_vacancy_timer);
    RUN_TEST(test_repeated_motion_reports_once);
    RUN_TEST(test_backoff_doubles_and_caps);
    RUN_TEST(test_backoff_jitter_is_clamped);
    RUN_TEST(test_thermistor_midpoint_is_25c);
    RUN_TEST(test_thermistor_warmer_reads_lower);
    RUN_TEST(test_thermistor_rejects_open_and_short);
    RUN_TEST(test_payload_exact_json);
    RUN_TEST(test_payload_negative_temperature);
    RUN_TEST(test_payload_too_small_buffer_writes_nothing);
    RUN_TEST(test_payload_rejects_unsafe_tokens);
    return UNITY_END();
}
