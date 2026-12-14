#pragma once

#include <stdint.h>

// The six-digit code a Bluetooth peripheral shows while it pairs (LE Secure
// Connections passkey entry), typed on the remote one digit at a time: the
// right encoder sets the digit under the cursor, the right button moves on,
// the left button goes back. Plain logic so test/test_passkey_entry can run it
// on the host.
class PasskeyEntry {
  public:
    static constexpr int kDigits = 6;

    void reset() {
        for (int &digit : digits) digit = 0;
        position = 0;
    }

    int cursor() const { return position; }
    int digit(int index) const {
        return index >= 0 && index < kDigits ? digits[index] : 0;
    }

    // The digit under the cursor from the encoder's count; any count wraps
    // into 0..9 so the encoder can turn past either end.
    void setDigit(long counts) {
        if (position >= kDigits) return;
        long value = counts % 10;
        if (value < 0) value += 10;
        digits[position] = static_cast<int>(value);
    }

    // Moves past the digit under the cursor. True once all six are set.
    bool next() {
        if (position < kDigits) ++position;
        return complete();
    }

    // Moves back one digit. False on the first digit: going back cancels.
    bool back() {
        if (position == 0) return false;
        if (position >= kDigits) position = kDigits - 1;
        --position;
        return true;
    }

    bool complete() const { return position >= kDigits; }

    // The code as NimBLE takes it (0..999999).
    uint32_t value() const {
        uint32_t code = 0;
        for (int digit : digits) code = code * 10 + static_cast<uint32_t>(digit);
        return code;
    }

  private:
    int digits[kDigits] = {};
    int position = 0;
};
