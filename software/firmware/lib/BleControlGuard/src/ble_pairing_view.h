#pragma once

#include <stdint.h>

// What the RADR's Bluetooth Pairing page shows, from the RAD BLE pairing
// callbacks (Security::Paired). The callbacks run on the NimBLE host task in
// any order the stack produces: a successful pairing reports
// pairingFinished(true) and closes the window, and the two may arrive either
// way round. The page must end on "Paired" in both cases.
//
// Pure and allocation-free so native tests cover every order.

namespace ble_pairing {

enum class Status : uint8_t {
    Closed,       // no window: nothing can pair
    Waiting,      // window open, no app has asked yet
    ShowingCode,  // an app is pairing: show `passkey` until it finishes
    Paired,       // the last pairing in this window succeeded
    Failed,       // the last pairing failed; the window is still open
};

struct View {
    Status status = Status::Closed;
    uint32_t passkey = 0;  // valid only while status == ShowingCode
};

class Tracker {
public:
    // The window opened (from the page, on a press of the remote's button).
    void windowOpened() {
        view_.status = Status::Waiting;
        view_.passkey = 0;
    }

    // The window closed: timed out, closed by the page, or after a success.
    void windowClosed() {
        view_.passkey = 0;
        if (view_.status != Status::Paired) view_.status = Status::Closed;
    }

    // A client started pairing inside the window.
    void passkeyShown(uint32_t passkey) {
        view_.status = Status::ShowingCode;
        view_.passkey = passkey % 1000000u;
    }

    // The pairing the code was shown for ended.
    void finished(bool paired) {
        view_.passkey = 0;
        view_.status = paired ? Status::Paired : Status::Failed;
    }

    View view() const { return view_; }

private:
    View view_;
};

// The six digits as shown on screen: "123 456" (always six, zero-padded).
// `out` must hold at least 8 bytes.
inline void formatPasskey(uint32_t passkey, char *out) {
    passkey %= 1000000u;
    char digits[6];
    for (int i = 5; i >= 0; --i) {
        digits[i] = static_cast<char>('0' + passkey % 10u);
        passkey /= 10u;
    }
    out[0] = digits[0];
    out[1] = digits[1];
    out[2] = digits[2];
    out[3] = ' ';
    out[4] = digits[3];
    out[5] = digits[4];
    out[6] = digits[5];
    out[7] = '\0';
}

}  // namespace ble_pairing
