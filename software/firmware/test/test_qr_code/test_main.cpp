#include <unity.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <qrcode.h>

#include "pages/qrCapacity.h"
#include "services/setupPortalPolicy.h"

using qr_capacity::byteCapacity;
using qr_capacity::DRAWN_ECC;
using qr_capacity::DRAWN_VERSION;
using qr_capacity::fits;

void setUp() {}
void tearDown() {}

namespace {

std::string text(std::size_t length, char fill = 'a') {
    return std::string(length, fill);
}

// The pairing page's QR URL: RAD_SERVER + "?ossm=" + code.
std::string pairingUrl(const char *server, const std::string &code) {
    return std::string(server) + "?ossm=" + code;
}

// Encodes into a buffer filled with a marker. `guardIntact` is false when
// anything past the symbol changed, or, for refused text, anything at all
// (a refusal leaves the caller's buffer as it was).
int8_t encode(const std::string &value, uint8_t version, uint8_t ecc,
              bool &guardIntact) {
    constexpr std::size_t kGuard = 512;
    static uint8_t buffer[4096 + kGuard];
    const std::size_t symbolBytes =
        version >= 1 && version <= 40 ? qrcode_getBufferSize(version) : 0;
    std::memset(buffer, 0xA5, sizeof(buffer));
    QRCode qrcode;
    const int8_t result =
        qrcode_initText(&qrcode, buffer, version, ecc, value.c_str());
    const std::size_t from = result == 0 ? symbolBytes : 0;
    guardIntact = true;
    for (std::size_t i = from; i < symbolBytes + kGuard; ++i) {
        if (buffer[i] != 0xA5) guardIntact = false;
    }
    return result;
}

}  // namespace

void test_byte_capacity_matches_the_specification() {
    // Bytes per symbol at levels low, medium, quartile and high.
    const std::size_t expected[10][4] = {
        {17, 14, 11, 7},     {32, 26, 20, 14},    {53, 42, 32, 24},
        {78, 62, 46, 34},    {106, 84, 60, 44},   {134, 106, 74, 58},
        {154, 122, 86, 64},  {192, 152, 108, 84}, {230, 180, 130, 98},
        {271, 213, 151, 119},
    };
    for (uint8_t version = 1; version <= 10; ++version) {
        for (uint8_t ecc = 0; ecc < 4; ++ecc) {
            TEST_ASSERT_EQUAL_UINT32(expected[version - 1][ecc],
                                     byteCapacity(version, ecc));
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(0, 0));
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(11, 0));
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(7, 4));
}

void test_the_drawn_symbol_holds_122_bytes() {
    // drawQRCode draws version 7 at the library's level 1, which is medium.
    TEST_ASSERT_EQUAL(7, DRAWN_VERSION);
    TEST_ASSERT_EQUAL(ECC_MEDIUM, DRAWN_ECC);
    TEST_ASSERT_EQUAL_UINT32(122, byteCapacity(DRAWN_VERSION, DRAWN_ECC));
    TEST_ASSERT_TRUE(fits(0, DRAWN_VERSION, DRAWN_ECC));
    TEST_ASSERT_TRUE(fits(122, DRAWN_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(123, DRAWN_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(600, DRAWN_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(1, 0, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(1, DRAWN_VERSION, 4));
}

void test_the_remotes_qr_texts_fit() {
    // The help page link, the setup network and the pairing link with the
    // longest code an OSSM may report, on every server.
    TEST_ASSERT_TRUE(fits(std::strlen("HTTPS://DOCS.RESEARCHANDDESIRE.COM/OSSM"),
                          DRAWN_VERSION, DRAWN_ECC));
    char wifi[64];
    TEST_ASSERT_TRUE(setupPortal::wifiQrValue(wifi, sizeof(wifi), "abcdefghjk"));
    TEST_ASSERT_TRUE(fits(std::strlen(wifi), DRAWN_VERSION, DRAWN_ECC));
    const std::string longestCode(12, 'X');
    for (const char *server :
         {"https://dashboard.researchanddesire.com",
          "https://staging.researchanddesire.com", "http://localhost:3000"}) {
        const std::string url = pairingUrl(server, longestCode);
        TEST_ASSERT_TRUE_MESSAGE(fits(url.size(), DRAWN_VERSION, DRAWN_ECC),
                                 url.c_str());
    }
}

void test_library_encodes_text_that_fits() {
    bool guardIntact = false;
    for (uint8_t ecc = 0; ecc < 4; ++ecc) {
        const std::size_t capacity = byteCapacity(DRAWN_VERSION, ecc);
        for (std::size_t length = 0; length <= capacity; ++length) {
            TEST_ASSERT_EQUAL(0, encode(text(length), DRAWN_VERSION, ecc, guardIntact));
            TEST_ASSERT_TRUE(guardIntact);
        }
    }
    // Digits and capitals pack tighter than bytes.
    TEST_ASSERT_EQUAL(0, encode(text(200, '7'), DRAWN_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_EQUAL(0, encode(text(150, 'A'), DRAWN_VERSION, ECC_MEDIUM, guardIntact));
}

void test_library_refuses_text_that_does_not_fit() {
    bool guardIntact = false;
    for (uint8_t ecc = 0; ecc < 4; ++ecc) {
        const std::size_t capacity = byteCapacity(DRAWN_VERSION, ecc);
        for (const std::size_t length :
             {capacity + 1, capacity + 2, std::size_t(155), std::size_t(195),
              std::size_t(300), std::size_t(512), std::size_t(2000)}) {
            if (length <= capacity) continue;
            TEST_ASSERT_EQUAL(-1, encode(text(length), DRAWN_VERSION, ecc, guardIntact));
            TEST_ASSERT_TRUE(guardIntact);
        }
    }
    // The pairing link with a code of a few hundred characters.
    const std::string url =
        pairingUrl("https://dashboard.researchanddesire.com", text(400, 'A'));
    TEST_ASSERT_EQUAL(-1, encode(url, DRAWN_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode(text(500, '7'), DRAWN_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_EQUAL(-1, encode(text(300, 'A'), DRAWN_VERSION, ECC_MEDIUM, guardIntact));
}

void test_library_refuses_unknown_versions_and_levels() {
    bool guardIntact = false;
    TEST_ASSERT_EQUAL(-1, encode("A", 0, ECC_LOW, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode("A", 41, ECC_LOW, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode("A", 3, 4, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(0, encode("A", 1, ECC_HIGH, guardIntact));
    TEST_ASSERT_EQUAL(0, encode("A", 40, ECC_LOW, guardIntact));
}

void test_library_draws_finder_patterns() {
    static uint8_t buffer[512];
    QRCode qrcode;
    const std::string url =
        pairingUrl("https://dashboard.researchanddesire.com", "A3F9XC");
    TEST_ASSERT_EQUAL(0, qrcode_initText(&qrcode, buffer, DRAWN_VERSION,
                                         DRAWN_ECC, url.c_str()));
    TEST_ASSERT_EQUAL(45, qrcode.size);
    // Top-left finder: dark ring, light ring, dark centre.
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 0, 0));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 6, 6));
    TEST_ASSERT_FALSE(qrcode_getModule(&qrcode, 1, 1));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 3, 3));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 44, 0));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 0, 44));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_byte_capacity_matches_the_specification);
    RUN_TEST(test_the_drawn_symbol_holds_122_bytes);
    RUN_TEST(test_the_remotes_qr_texts_fit);
    RUN_TEST(test_library_encodes_text_that_fits);
    RUN_TEST(test_library_refuses_text_that_does_not_fit);
    RUN_TEST(test_library_refuses_unknown_versions_and_levels);
    RUN_TEST(test_library_draws_finder_patterns);
    return UNITY_END();
}
