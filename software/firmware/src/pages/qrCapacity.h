#ifndef QR_CAPACITY_H
#define QR_CAPACITY_H

#include <cstddef>
#include <cstdint>

// How much text a QR symbol holds, so drawQRCode can refuse text that does
// not fit before it asks the encoder for a symbol. Pure: covered natively by
// test/test_qr_code.
namespace qr_capacity {

// The QR library's error correction levels (qrcode.h ECC_*).
enum Ecc : uint8_t { Low = 0, Medium = 1, Quartile = 2, High = 3 };

constexpr uint8_t MAX_VERSION = 10;

// Data codewords for versions 1 to 10 at each level (QR code specification,
// the same numbers as the library's tables).
constexpr uint16_t DATA_CODEWORDS[4][MAX_VERSION] = {
    {19, 34, 55, 80, 108, 136, 156, 194, 232, 274},  // Low
    {16, 28, 44, 64, 86, 108, 124, 154, 182, 216},   // Medium
    {13, 22, 34, 48, 62, 76, 88, 110, 132, 154},     // Quartile
    {9, 16, 26, 36, 46, 60, 66, 86, 100, 122},       // High
};

// The most bytes of text a symbol of `version` holds at `ecc`, counted in
// byte mode: a 4-bit mode indicator, a character count of 8 bits (versions
// 1 to 9) or 16 bits (10), and 8 bits per byte. Text the library encodes as
// numbers or capitals needs fewer bits, so this bounds any text. 0 for a
// version or level outside the table.
constexpr std::size_t byteCapacity(uint8_t version, uint8_t ecc) {
    if (version < 1 || version > MAX_VERSION || ecc > High) return 0;
    const std::size_t countBits = version < 10 ? 8 : 16;
    return (DATA_CODEWORDS[ecc][version - 1] * 8u - 4u - countBits) / 8u;
}

// The symbol drawQRCode draws: version 7 (45x45 modules) at level medium,
// which holds 122 bytes.
constexpr uint8_t DRAWN_VERSION = 7;
constexpr uint8_t DRAWN_ECC = Medium;

// Whether text of `length` bytes fits a symbol of `version` at `ecc`.
constexpr bool fits(std::size_t length, uint8_t version, uint8_t ecc) {
    return byteCapacity(version, ecc) > 0 && length <= byteCapacity(version, ecc);
}

}  // namespace qr_capacity

#endif  // QR_CAPACITY_H
