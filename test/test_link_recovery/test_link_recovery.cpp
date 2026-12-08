// LinkRecovery: restarts after the module stopped answering, and the later starts once they ran out.
#include "openosc/companion/link_recovery.hpp"
#include <unity.h>

using namespace openosc::companion;

void setUp() {}
void tearDown() {}

namespace {
// Uses up the restarts: each expired Status restarts the link, the Hello of the last one fails.
uint32_t exhaust(LinkRecovery &recovery, uint32_t now) {
    for (unsigned i = 0; i < LinkRecovery::Attempts; ++i) TEST_ASSERT_TRUE(recovery.expired(Command::Status, now += 100));
    TEST_ASSERT_FALSE(recovery.helloExpired(now += 100));
    return now;
}

void test_module_never_answered_is_not_woken_again() {
    LinkRecovery recovery;
    recovery.unavailable(1000);
    TEST_ASSERT_FALSE(recovery.retryDue(1000 + LinkRecovery::RetryMaxMs * 2));
}

void test_later_starts_back_off_up_to_the_limit() {
    LinkRecovery recovery;
    uint32_t now = exhaust(recovery, 0);
    uint32_t delay = LinkRecovery::RetryFirstMs;
    for (unsigned i = 0; i < 8; ++i) {
        recovery.unavailable(now);
        TEST_ASSERT_FALSE(recovery.retryDue(now + delay - 1));
        TEST_ASSERT_TRUE(recovery.retryDue(now + delay));
        now += delay;
        recovery.retrying(now);
        TEST_ASSERT_FALSE(recovery.retryDue(now));
        TEST_ASSERT_FALSE(recovery.helloExpired(now += 100)); // No restarts left: unavailable again.
        delay = delay * 2 > LinkRecovery::RetryMaxMs ? LinkRecovery::RetryMaxMs : delay * 2;
    }
}

void test_a_stable_link_starts_over() {
    LinkRecovery recovery;
    uint32_t now = exhaust(recovery, 0);
    recovery.unavailable(now);
    now += LinkRecovery::RetryFirstMs;
    recovery.retrying(now);
    recovery.replied(now + 10);
    recovery.replied(now += LinkRecovery::StableMs);
    TEST_ASSERT_EQUAL_UINT(0, recovery.used());
    now = exhaust(recovery, now);
    recovery.unavailable(now);
    TEST_ASSERT_TRUE(recovery.retryDue(now + LinkRecovery::RetryFirstMs)); // The first delay again.
}

void test_cancel_and_user_start_drop_the_planned_start() {
    LinkRecovery recovery;
    uint32_t now = exhaust(recovery, 0);
    recovery.unavailable(now);
    recovery.cancel();
    TEST_ASSERT_FALSE(recovery.retryDue(now + LinkRecovery::RetryMaxMs));
    recovery.unavailable(now);
    recovery = {}; // Link::start()
    TEST_ASSERT_FALSE(recovery.retryDue(now + LinkRecovery::RetryMaxMs));
}
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_module_never_answered_is_not_woken_again);
    RUN_TEST(test_later_starts_back_off_up_to_the_limit);
    RUN_TEST(test_a_stable_link_starts_over);
    RUN_TEST(test_cancel_and_user_start_drop_the_planned_start);
    return UNITY_END();
}
