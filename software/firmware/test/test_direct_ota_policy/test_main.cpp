#include <unity.h>

#include <initializer_list>

#include "../../src/services/directOtaPolicy.h"

using directOta::offeredOnTrack;
using directOta::transferAllowed;
using directOta::verificationTrack;

// The decisions are constexpr, so the release tracks are also pinned at
// compile time.
static_assert(!offeredOnTrack("main"), "main builds must not offer direct OTA");
static_assert(!offeredOnTrack("staging"), "staging builds must not offer direct OTA");
static_assert(offeredOnTrack("dev"), "development builds keep direct OTA");

void setUp() {}
void tearDown() {}

void test_release_tracks_do_not_offer_direct_ota() {
    TEST_ASSERT_FALSE(offeredOnTrack("main"));
    TEST_ASSERT_FALSE(offeredOnTrack("staging"));
}

void test_development_track_offers_direct_ota() {
    TEST_ASSERT_TRUE(offeredOnTrack("dev"));
}

void test_unknown_or_missing_tracks_count_as_release() {
    TEST_ASSERT_FALSE(offeredOnTrack(nullptr));
    TEST_ASSERT_FALSE(offeredOnTrack(""));
    TEST_ASSERT_FALSE(offeredOnTrack("test"));
    TEST_ASSERT_FALSE(offeredOnTrack("development"));
    TEST_ASSERT_FALSE(offeredOnTrack("Dev"));
    TEST_ASSERT_FALSE(offeredOnTrack("dev "));
    TEST_ASSERT_FALSE(offeredOnTrack("de"));
    TEST_ASSERT_FALSE(offeredOnTrack("devx"));
}

void test_release_builds_refuse_both_image_transfers() {
    for (const char* track : {"main", "staging", "", "test"}) {
        TEST_ASSERT_FALSE(transferAllowed(track, "application"));
        TEST_ASSERT_FALSE(transferAllowed(track, "filesystem"));
    }
    TEST_ASSERT_FALSE(transferAllowed(nullptr, "application"));
    TEST_ASSERT_FALSE(transferAllowed(nullptr, "filesystem"));
}

void test_development_builds_allow_both_image_transfers() {
    TEST_ASSERT_TRUE(transferAllowed("dev", "application"));
    TEST_ASSERT_TRUE(transferAllowed("dev", "filesystem"));
}

void test_restart_preflight_is_not_an_image_transfer() {
    TEST_ASSERT_TRUE(transferAllowed("main", "restart"));
    TEST_ASSERT_TRUE(transferAllowed("staging", "restart"));
    TEST_ASSERT_TRUE(transferAllowed("dev", "restart"));
}

void test_missing_component_is_refused() {
    TEST_ASSERT_FALSE(transferAllowed("main", nullptr));
    TEST_ASSERT_FALSE(transferAllowed("dev", nullptr));
}

void test_release_builds_verify_their_own_track() {
    TEST_ASSERT_EQUAL_STRING("main", verificationTrack("main"));
    TEST_ASSERT_EQUAL_STRING("staging", verificationTrack("staging"));
}

void test_other_builds_name_no_track() {
    TEST_ASSERT_NULL(verificationTrack("dev"));
    TEST_ASSERT_NULL(verificationTrack("test"));
    TEST_ASSERT_NULL(verificationTrack(""));
    TEST_ASSERT_NULL(verificationTrack(nullptr));
    TEST_ASSERT_NULL(verificationTrack("Main"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_release_tracks_do_not_offer_direct_ota);
    RUN_TEST(test_development_track_offers_direct_ota);
    RUN_TEST(test_unknown_or_missing_tracks_count_as_release);
    RUN_TEST(test_release_builds_refuse_both_image_transfers);
    RUN_TEST(test_development_builds_allow_both_image_transfers);
    RUN_TEST(test_restart_preflight_is_not_an_image_transfer);
    RUN_TEST(test_missing_component_is_refused);
    RUN_TEST(test_release_builds_verify_their_own_track);
    RUN_TEST(test_other_builds_name_no_track);
    return UNITY_END();
}
