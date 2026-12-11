// The REL/Power key: REL's tap window follows the power-off hold setting (include/openosc/application/power_hold.hpp,
// KeyGestures::powerCommit, KeyInput::powerCommit).
#include "openosc/application/power_hold.hpp"
#include "openosc/input/key_input.hpp"
#include <unity.h>

using namespace openosc;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t Rel = Keypad::Relative;
// One REL stroke held `ms` (raw), polled every millisecond as the SysTick does: the events of the whole stroke.
template <class Sample> KeyEvents::Mask stroke(Sample sample, uint32_t &now, uint32_t ms) {
    KeyEvents::Mask shortPress = 0;
    for (uint32_t i = 0; i < 50; ++i) shortPress |= sample(0, now++).shortPress;
    for (uint32_t i = 0; i < ms; ++i) shortPress |= sample(Rel, now++).shortPress;
    for (uint32_t i = 0; i < 50; ++i) shortPress |= sample(0, now++).shortPress;
    return shortPress & Rel;
}
KeyEvents::Mask gesture(KeyGestures &keys, uint32_t &now, uint32_t ms) {
    return stroke([&](uint32_t k, uint32_t t) { return keys.poll(k, t); }, now, ms);
}
} // namespace

// Half the hold, at most the factory's 500 ms.
void test_commit_follows_the_hold() {
    TEST_ASSERT_EQUAL_UINT32(250, PowerHold::commitMs(500));
    TEST_ASSERT_EQUAL_UINT32(375, PowerHold::commitMs(750));
    TEST_ASSERT_EQUAL_UINT32(500, PowerHold::commitMs(1000));
    TEST_ASSERT_EQUAL_UINT32(500, PowerHold::commitMs(1500));
    TEST_ASSERT_EQUAL_UINT32(500, PowerHold::commitMs(2000));
}
// The held time counts from the debounced press (25 ms after the raw edge) to the raw release.
void test_default_window_is_the_factorys() {
    KeyGestures keys;
    uint32_t now = 0;
    keys.poll(0, now++);
    TEST_ASSERT_EQUAL_UINT32(Rel, gesture(keys, now, 100));
    TEST_ASSERT_EQUAL_UINT32(Rel, gesture(keys, now, 500)); // Held 475 ms.
    TEST_ASSERT_EQUAL_UINT32(0, gesture(keys, now, 530));   // Held 505 ms: the progress, no REL.
    TEST_ASSERT_EQUAL_UINT32(0, gesture(keys, now, 1000));
}
void test_short_window() {
    KeyGestures keys;
    keys.powerCommit(PowerHold::commitMs(500));
    uint32_t now = 0;
    keys.poll(0, now++);
    TEST_ASSERT_EQUAL_UINT32(Rel, gesture(keys, now, 100));
    TEST_ASSERT_EQUAL_UINT32(Rel, gesture(keys, now, 270)); // Held 245 ms.
    TEST_ASSERT_EQUAL_UINT32(0, gesture(keys, now, 280));   // Held 255 ms.
    TEST_ASSERT_EQUAL_UINT32(0, gesture(keys, now, 400));
}
// KeyInput replaces its gestures on reset() and wake(): the window set before stays.
void test_key_input_keeps_the_window() {
    static KeyInput input; // Its queue is large for the stack.
    uint32_t now = 0;
    input.powerCommit(250);
    input.reset(0, now);
    const auto sample = [&](uint32_t k, uint32_t t) {
        input.sample(k, t);
        KeyEvents events;
        for (TimedKeyEvents e; input.take(e);) events.shortPress |= e.events.shortPress;
        return events;
    };
    TEST_ASSERT_EQUAL_UINT32(Rel, stroke(sample, now, 200));
    TEST_ASSERT_EQUAL_UINT32(0, stroke(sample, now, 300));
    input.reset(0, now);
    TEST_ASSERT_EQUAL_UINT32(0, stroke(sample, now, 300));
    input.powerCommit(KeyGestures::PowerCommitMs);
    TEST_ASSERT_EQUAL_UINT32(Rel, stroke(sample, now, 300));
}
// The progress from the end of the window to the power-off.
void test_progress_from_the_window() {
    TEST_ASSERT_EQUAL_INT(-1, PowerHold::percent(true, 249, 500, 250));
    TEST_ASSERT_EQUAL_INT(0, PowerHold::percent(true, 250, 500, 250));
    TEST_ASSERT_EQUAL_INT(50, PowerHold::percent(true, 375, 500, 250));
    TEST_ASSERT_EQUAL_INT(100, PowerHold::percent(true, 500, 500, 250));
    TEST_ASSERT_EQUAL_INT(-1, PowerHold::percent(false, 400, 500, 250));
    TEST_ASSERT_EQUAL_INT(-1, PowerHold::percent(true, 499, 2000)); // The defaults: the factory's 500 ms.
    TEST_ASSERT_EQUAL_INT(50, PowerHold::percent(true, 1250, 2000));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_commit_follows_the_hold);
    RUN_TEST(test_default_window_is_the_factorys);
    RUN_TEST(test_short_window);
    RUN_TEST(test_key_input_keeps_the_window);
    RUN_TEST(test_progress_from_the_window);
    return UNITY_END();
}
