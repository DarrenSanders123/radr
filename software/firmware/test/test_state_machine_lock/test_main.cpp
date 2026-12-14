#include <unity.h>

#include <cstdint>
#include <vector>

// The native environment builds no application sources; these headers are
// pure. The FreeRTOS port lives in src/utils/RecusiveMutex.h.
#include "../../include/boost/sml.hpp"
#include "../../src/utils/waitingLock.h"

namespace sml = boost::sml;

namespace {

// Stands in for a FreeRTOS recursive mutex seen from one task: `refusals`
// takes fail as if another task held it for the whole wait.
struct FakePort {
    using Handle = int;
    static int created;
    static int destroyed;
    static int refusals;
    static int depth;
    static int strayGives;
    static std::vector<uint32_t> takeWaits;
    static std::vector<uint32_t> reportedWaits;

    static void reset() {
        created = destroyed = refusals = depth = strayGives = 0;
        takeWaits.clear();
        reportedWaits.clear();
    }
    static Handle create() {
        ++created;
        return 7;
    }
    static void destroy(Handle) { ++destroyed; }
    static bool take(Handle, uint32_t waitMs) {
        takeWaits.push_back(waitMs);
        if (refusals > 0) {
            --refusals;
            return false;
        }
        ++depth;
        return true;
    }
    static bool give(Handle) {
        if (depth == 0) return false;
        --depth;
        return true;
    }
    static void waiting(Handle, uint32_t waitedMs) {
        reportedWaits.push_back(waitedMs);
    }
    static void givenWithoutHolding(Handle) { ++strayGives; }
};

int FakePort::created = 0;
int FakePort::destroyed = 0;
int FakePort::refusals = 0;
int FakePort::depth = 0;
int FakePort::strayGives = 0;
std::vector<uint32_t> FakePort::takeWaits;
std::vector<uint32_t> FakePort::reportedWaits;

using Lock = WaitingRecursiveLock<FakePort, 5000>;

// A one-state machine whose action records whether the lock was held.
struct go {};
int depthInAction = -1;
int actions = 0;

struct Machine {
    auto operator()() const {
        using namespace sml;
        return make_transition_table(*"idle"_s + event<go> / [] {
            depthInAction = FakePort::depth;
            ++actions;
        } = "idle"_s);
    }
};

}  // namespace

void setUp() {
    FakePort::reset();
    depthInAction = -1;
    actions = 0;
}
void tearDown() {}

void test_lock_waits_until_it_holds_the_mutex() {
    Lock lock;
    FakePort::refusals = 3;
    lock.lock();
    TEST_ASSERT_EQUAL(1, FakePort::depth);
    TEST_ASSERT_EQUAL(4, FakePort::takeWaits.size());
    for (uint32_t wait : FakePort::takeWaits) TEST_ASSERT_EQUAL_UINT32(5000, wait);
    TEST_ASSERT_EQUAL(3, FakePort::reportedWaits.size());
    TEST_ASSERT_EQUAL_UINT32(5000, FakePort::reportedWaits[0]);
    TEST_ASSERT_EQUAL_UINT32(10000, FakePort::reportedWaits[1]);
    TEST_ASSERT_EQUAL_UINT32(15000, FakePort::reportedWaits[2]);
    lock.unlock();
    TEST_ASSERT_EQUAL(0, FakePort::depth);
    TEST_ASSERT_EQUAL(0, FakePort::strayGives);
}

void test_free_mutex_is_taken_without_a_report() {
    Lock lock;
    lock.lock();
    TEST_ASSERT_EQUAL(1, FakePort::depth);
    TEST_ASSERT_EQUAL(0, FakePort::reportedWaits.size());
    lock.unlock();
}

void test_lock_is_recursive() {
    Lock lock;
    lock.lock();
    lock.lock();
    TEST_ASSERT_EQUAL(2, FakePort::depth);
    lock.unlock();
    TEST_ASSERT_EQUAL(1, FakePort::depth);
    lock.unlock();
    TEST_ASSERT_EQUAL(0, FakePort::depth);
    TEST_ASSERT_EQUAL(0, FakePort::strayGives);
}

void test_unlock_without_holding_is_reported() {
    Lock lock;
    lock.unlock();
    TEST_ASSERT_EQUAL(1, FakePort::strayGives);
    TEST_ASSERT_EQUAL(0, FakePort::depth);
}

void test_try_lock_does_not_wait() {
    Lock lock;
    FakePort::refusals = 1;
    TEST_ASSERT_FALSE(lock.try_lock());
    TEST_ASSERT_TRUE(lock.try_lock());
    TEST_ASSERT_EQUAL(2, FakePort::takeWaits.size());
    TEST_ASSERT_EQUAL_UINT32(0, FakePort::takeWaits[0]);
    TEST_ASSERT_EQUAL_UINT32(0, FakePort::takeWaits[1]);
    TEST_ASSERT_EQUAL(0, FakePort::reportedWaits.size());
    lock.unlock();
}

void test_lock_is_created_and_destroyed_once() {
    {
        Lock lock;
        TEST_ASSERT_EQUAL(1, FakePort::created);
    }
    TEST_ASSERT_EQUAL(1, FakePort::destroyed);
}

// The state machine runs an event's action only while it holds the lock,
// also after waiting for it, and gives it back afterwards.
void test_state_machine_processes_events_only_with_the_lock() {
    sml::sm<Machine, sml::thread_safe<Lock>> machine;
    TEST_ASSERT_TRUE(machine.process_event(go{}));
    TEST_ASSERT_EQUAL(1, actions);
    TEST_ASSERT_EQUAL(1, depthInAction);
    TEST_ASSERT_EQUAL(0, FakePort::depth);

    FakePort::refusals = 2;
    TEST_ASSERT_TRUE(machine.process_event(go{}));
    TEST_ASSERT_EQUAL(2, actions);
    TEST_ASSERT_EQUAL(1, depthInAction);
    TEST_ASSERT_EQUAL(2, FakePort::reportedWaits.size());
    TEST_ASSERT_EQUAL(0, FakePort::depth);
    TEST_ASSERT_EQUAL(0, FakePort::strayGives);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_lock_waits_until_it_holds_the_mutex);
    RUN_TEST(test_free_mutex_is_taken_without_a_report);
    RUN_TEST(test_lock_is_recursive);
    RUN_TEST(test_unlock_without_holding_is_reported);
    RUN_TEST(test_try_lock_does_not_wait);
    RUN_TEST(test_lock_is_created_and_destroyed_once);
    RUN_TEST(test_state_machine_processes_events_only_with_the_lock);
    return UNITY_END();
}
