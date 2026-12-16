#include <string.h>
#include <unity.h>

#include "Backoff.h"
#include "Debouncer.h"
#include "Occupancy.h"
#include "Payload.h"
#include "RingBuffer.h"

using namespace rumsnod;

void setUp() {}
void tearDown() {}

// --- Debouncer ---
void test_debounce_ignores_bounces() {
    Debouncer d(50);
    TEST_ASSERT_TRUE(d.update(true, 0) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.update(false, 10) == Debouncer::Edge::None);  // studs
    TEST_ASSERT_TRUE(d.update(true, 20) == Debouncer::Edge::None);
    TEST_ASSERT_TRUE(d.update(true, 60) == Debouncer::Edge::None);   // bara 40 ms stabil
    TEST_ASSERT_TRUE(d.update(true, 70) == Debouncer::Edge::Rising);
    TEST_ASSERT_TRUE(d.update(true, 200) == Debouncer::Edge::None);  // ingen dubbelkant
    TEST_ASSERT_TRUE(d.state());
}

void test_debounce_survives_millis_wraparound() {
    Debouncer d(50);
    uint32_t t = 0xFFFFFFF0u;
    d.update(true, t);
    TEST_ASSERT_TRUE(d.update(true, t + 60) == Debouncer::Edge::Rising);  // t+60 slår runt
}

// --- RingBuffer ---
void test_ring_overwrites_oldest_and_counts_drops() {
    RingBuffer<int, 3> rb;
    for (int i = 1; i <= 5; ++i) rb.push(i);
    int out[3];
    TEST_ASSERT_EQUAL_UINT(3, rb.peek(out, 3));
    TEST_ASSERT_EQUAL_INT(3, out[0]);
    TEST_ASSERT_EQUAL_INT(5, out[2]);
    TEST_ASSERT_EQUAL_UINT32(2, rb.dropped());
}

void test_ring_peek_does_not_remove_until_drop() {
    RingBuffer<int, 4> rb;
    rb.push(1); rb.push(2); rb.push(3);
    int out[4];
    rb.peek(out, 2);
    TEST_ASSERT_EQUAL_UINT(3, rb.size());  // ett misslyckat sändförsök tappar inget
    rb.drop(2);
    TEST_ASSERT_EQUAL_UINT(1, rb.size());
    rb.peek(out, 4);
    TEST_ASSERT_EQUAL_INT(3, out[0]);
    rb.drop(10);  // mer än som finns
    TEST_ASSERT_TRUE(rb.empty());
}

// --- Occupancy ---
void test_door_close_then_motion_is_occupied() {
    OccupancyTracker o(600);
    o.onDoorClosed(100);
    TEST_ASSERT_TRUE(o.onMotion(130) == OccupancyTracker::Change::BecameOccupied);
    TEST_ASSERT_TRUE(o.tick(2000) == OccupancyTracker::Change::None);  // rörelse avbröt nedräkningen
}

void test_door_close_without_motion_is_vacant() {
    OccupancyTracker o(600);
    o.onMotion(0);
    o.onDoorClosed(100);
    TEST_ASSERT_TRUE(o.tick(699) == OccupancyTracker::Change::None);
    TEST_ASSERT_TRUE(o.tick(700) == OccupancyTracker::Change::BecameVacant);
    TEST_ASSERT_TRUE(o.state() == OccupancyTracker::State::Vacant);
    TEST_ASSERT_TRUE(o.tick(5000) == OccupancyTracker::Change::None);  // rapporteras en gång
}

void test_repeated_motion_reports_once() {
    OccupancyTracker o;
    TEST_ASSERT_TRUE(o.onMotion(1) == OccupancyTracker::Change::BecameOccupied);
    TEST_ASSERT_TRUE(o.onMotion(2) == OccupancyTracker::Change::None);
}

// --- Backoff ---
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

void test_backoff_jitter_shortens_at_most_half() {
    Backoff b(1000, 30000);
    TEST_ASSERT_EQUAL_UINT32(500, b.nextDelayMs(1.0f));
    TEST_ASSERT_EQUAL_UINT32(2000, b.nextDelayMs(-3.0f));  // klampas till 0
}

// --- Payload ---
void test_payload_exact_json() {
    Event ev[2] = {{1, 12, EventType::DoorOpen, 0}, {2, 13, EventType::Temperature, 215}};
    char buf[256];
    size_t n = encodeBatch("rum-412", "0.1.0", 3, ev, 2, buf, sizeof buf);
    TEST_ASSERT_EQUAL_STRING(
        "{\"node\":\"rum-412\",\"fw\":\"0.1.0\",\"dropped\":3,\"events\":["
        "{\"seq\":1,\"t\":12,\"type\":\"door_open\",\"v\":0},"
        "{\"seq\":2,\"t\":13,\"type\":\"temperature\",\"v\":215}]}",
        buf);
    TEST_ASSERT_EQUAL_UINT(strlen(buf), n);
}

void test_payload_too_small_buffer_writes_nothing() {
    Event ev[1] = {{1, 1, EventType::Motion, 0}};
    char buf[40];
    TEST_ASSERT_EQUAL_UINT(0, encodeBatch("rum-1", "0.1.0", 0, ev, 1, buf, sizeof buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_payload_rejects_unsafe_node_id() {
    char buf[128];
    TEST_ASSERT_EQUAL_UINT(0, encodeBatch("rum\"412", "0.1.0", 0, nullptr, 0, buf, sizeof buf));
    TEST_ASSERT_FALSE(validNodeId(""));
    TEST_ASSERT_TRUE(validNodeId("rum-412"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_debounce_ignores_bounces);
    RUN_TEST(test_debounce_survives_millis_wraparound);
    RUN_TEST(test_ring_overwrites_oldest_and_counts_drops);
    RUN_TEST(test_ring_peek_does_not_remove_until_drop);
    RUN_TEST(test_door_close_then_motion_is_occupied);
    RUN_TEST(test_door_close_without_motion_is_vacant);
    RUN_TEST(test_repeated_motion_reports_once);
    RUN_TEST(test_backoff_doubles_and_caps);
    RUN_TEST(test_backoff_jitter_shortens_at_most_half);
    RUN_TEST(test_payload_exact_json);
    RUN_TEST(test_payload_too_small_buffer_writes_nothing);
    RUN_TEST(test_payload_rejects_unsafe_node_id);
    return UNITY_END();
}
