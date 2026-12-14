#include <unity.h>

#include <cstdint>
#include <cstring>
#include <string>

// The native environment builds no application sources; this header is pure.
#include "../../src/services/setupPortalPolicy.h"

using setupPortal::makePassword;
using setupPortal::PASSWORD_ALPHABET;
using setupPortal::PASSWORD_ALPHABET_SIZE;
using setupPortal::PASSWORD_LENGTH;
using setupPortal::routeRefused;
using setupPortal::validPassword;
using setupPortal::wifiQrValue;

void setUp() {}
void tearDown() {}

namespace {

// Hands out the given bytes in order, then repeats the last one.
struct ByteSequence {
    const uint8_t *bytes;
    std::size_t count;
    std::size_t next = 0;
    uint8_t operator()() {
        const uint8_t value = bytes[next < count ? next : count - 1];
        if (next < count) ++next;
        return value;
    }
};

}  // namespace

void setup_pages_stay_and_upload_erase_restart_and_info_are_refused() {
    for (const char *path : {"/", "/wifi", "/0wifi", "/wifisave", "/exit",
                             "/generate_204", "/hotspot-detect.html"}) {
        TEST_ASSERT_FALSE_MESSAGE(routeRefused(path), path);
    }
    for (const char *path : {"/erase", "/restart", "/info", "/param",
                             "/paramsave", "/close", "/status", "/update",
                             "/u"}) {
        TEST_ASSERT_TRUE_MESSAGE(routeRefused(path), path);
    }
    TEST_ASSERT_TRUE(routeRefused(nullptr));
}

void the_portal_menu_offers_only_the_network_form_and_exit() {
    TEST_ASSERT_EQUAL(2, setupPortal::MENU_SIZE);
    TEST_ASSERT_EQUAL_STRING("wifi", setupPortal::MENU[0]);
    TEST_ASSERT_EQUAL_STRING("exit", setupPortal::MENU[1]);
}

void the_portal_closes_after_five_idle_minutes() {
    TEST_ASSERT_EQUAL(300, setupPortal::IDLE_TIMEOUT_S);
}

void the_alphabet_has_no_look_alikes() {
    TEST_ASSERT_EQUAL(31, PASSWORD_ALPHABET_SIZE);
    for (char c : {'i', 'l', 'o', '0', '1', 'I', 'O'}) {
        TEST_ASSERT_NULL(std::strchr(PASSWORD_ALPHABET, c));
    }
}

void a_password_is_ten_symbols_from_the_alphabet() {
    // WPA2 needs 8 to 63 characters.
    TEST_ASSERT_TRUE(PASSWORD_LENGTH >= 8 && PASSWORD_LENGTH <= 63);
    const uint8_t bytes[] = {0, 1, 2, 30, 31, 32, 61, 62, 100, 247};
    char password[PASSWORD_LENGTH + 1];
    makePassword(password, ByteSequence{bytes, sizeof(bytes)});
    TEST_ASSERT_EQUAL(PASSWORD_LENGTH, std::strlen(password));
    TEST_ASSERT_TRUE(validPassword(password));
    // byte % 31: 0 1 2 30 0 1 30 0 7 30
    TEST_ASSERT_EQUAL_STRING("abc9ab9ah9", password);
}

void biased_bytes_are_drawn_again() {
    // 248 = 8 * 31; bytes 248..255 would favour the first eight symbols.
    const uint8_t bytes[] = {248, 255, 250, 3, 249, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    char password[PASSWORD_LENGTH + 1];
    makePassword(password, ByteSequence{bytes, sizeof(bytes)});
    TEST_ASSERT_EQUAL_STRING("defghjkmnp", password);
}

void two_sources_give_two_passwords() {
    const uint8_t first[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    const uint8_t second[] = {10, 9, 8, 7, 6, 5, 4, 3, 2, 1};
    char a[PASSWORD_LENGTH + 1];
    char b[PASSWORD_LENGTH + 1];
    makePassword(a, ByteSequence{first, sizeof(first)});
    makePassword(b, ByteSequence{second, sizeof(second)});
    TEST_ASSERT_TRUE(std::strcmp(a, b) != 0);
}

void only_our_passwords_are_valid() {
    TEST_ASSERT_TRUE(validPassword("abcdefghjk"));
    TEST_ASSERT_FALSE(validPassword(nullptr));
    TEST_ASSERT_FALSE(validPassword(""));
    TEST_ASSERT_FALSE(validPassword("abcdefghj"));
    TEST_ASSERT_FALSE(validPassword("abcdefghjkm"));
    TEST_ASSERT_FALSE(validPassword("abcdefghj1"));
    TEST_ASSERT_FALSE(validPassword("abcdefghj;"));
    TEST_ASSERT_FALSE(validPassword("ABCDEFGHJK"));
}

void the_qr_code_joins_the_setup_network_with_wpa() {
    char value[64];
    TEST_ASSERT_TRUE(wifiQrValue(value, sizeof(value), "k7m3x9pq2r"));
    TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:RADR Setup;P:k7m3x9pq2r;;", value);
    TEST_ASSERT_NULL(std::strstr(value, "nopass"));
}

void no_qr_code_without_a_password() {
    char value[64] = "stale";
    TEST_ASSERT_FALSE(wifiQrValue(value, sizeof(value), ""));
    TEST_ASSERT_EQUAL_STRING("", value);
    std::strcpy(value, "stale");
    TEST_ASSERT_FALSE(wifiQrValue(value, sizeof(value), nullptr));
    TEST_ASSERT_EQUAL_STRING("", value);
    std::strcpy(value, "stale");
    TEST_ASSERT_FALSE(wifiQrValue(value, sizeof(value), "short"));
    TEST_ASSERT_EQUAL_STRING("", value);
}

void a_short_buffer_gives_no_qr_code() {
    const std::string full = "WIFI:T:WPA;S:RADR Setup;P:k7m3x9pq2r;;";
    char value[64];
    TEST_ASSERT_FALSE(wifiQrValue(value, full.size(), "k7m3x9pq2r"));
    TEST_ASSERT_EQUAL_STRING("", value);
    TEST_ASSERT_TRUE(wifiQrValue(value, full.size() + 1, "k7m3x9pq2r"));
    TEST_ASSERT_FALSE(wifiQrValue(value, 0, "k7m3x9pq2r"));
    TEST_ASSERT_FALSE(wifiQrValue(nullptr, sizeof(value), "k7m3x9pq2r"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(setup_pages_stay_and_upload_erase_restart_and_info_are_refused);
    RUN_TEST(the_portal_menu_offers_only_the_network_form_and_exit);
    RUN_TEST(the_portal_closes_after_five_idle_minutes);
    RUN_TEST(the_alphabet_has_no_look_alikes);
    RUN_TEST(a_password_is_ten_symbols_from_the_alphabet);
    RUN_TEST(biased_bytes_are_drawn_again);
    RUN_TEST(two_sources_give_two_passwords);
    RUN_TEST(only_our_passwords_are_valid);
    RUN_TEST(the_qr_code_joins_the_setup_network_with_wpa);
    RUN_TEST(no_qr_code_without_a_password);
    RUN_TEST(a_short_buffer_gives_no_qr_code);
    return UNITY_END();
}
