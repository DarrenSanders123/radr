#pragma once

#include <ArduinoJson.h>

#include <cstddef>
#include <cstring>

// What the remote knows about the security of its link to an OSSM. An OSSM in
// RAD BLE Paired mode answers only after the remote has paired with it (a
// six-digit code shown on the OSSM, typed on the remote) and reports
// "security":"paired" in its Protocol Info, which stays readable before
// pairing. Plain logic so test/test_ossm_link_security can run it on the host.
namespace ossm_link {

enum class Security { Unknown, Open, Paired };

// The "security" field of the OSSM's Protocol Info JSON. A document without
// it comes from a library older than Paired mode, which is Open.
inline Security parseSecurity(const char *json, size_t length) {
    if (json == nullptr || length == 0) return Security::Unknown;
    JsonDocument document;
    if (deserializeJson(document, json, length) != DeserializationError::Ok)
        return Security::Unknown;
    if (!document["protocol"].is<const char *>()) return Security::Unknown;
    const char *security = document["security"] | "open";
    if (std::strcmp(security, "paired") == 0) return Security::Paired;
    if (std::strcmp(security, "open") == 0) return Security::Open;
    return Security::Unknown;
}

// What the remote does once it knows the OSSM's security (secureLink).
enum class Step {
    Connect,       // an open OSSM: connect as before (it never gets Wi-Fi)
    AskToPair,     // no bond yet: drop the link and ask the person first
    Secure,        // encrypt with the bond, or pair now (Pair was pressed)
};

// `pairNow` is set when the person pressed Pair for this connection; `bonded`
// when the remote holds a bond for this OSSM. The first pairing is asked for
// before it starts: the OSSM shows a code only while its Bluetooth pairing is
// open, and drops a link that has not paired within a minute.
inline Step nextStep(Security security, bool pairNow, bool bonded) {
    if (security != Security::Paired) return Step::Connect;
    if (!pairNow && !bonded) return Step::AskToPair;
    return Step::Secure;
}

// LE Secure Connections keys are always 16 bytes.
constexpr unsigned kPairedKeySize = 16;

// The remote's Wi-Fi password goes only to a Paired OSSM over a link
// encrypted with a key from code pairing (authenticated). An open OSSM, or a
// link encrypted without a code, never gets it.
inline bool maySendWifiPassword(Security security, bool encrypted,
                                bool authenticated, unsigned keySize) {
    return security == Security::Paired && encrypted && authenticated &&
           keySize >= kPairedKeySize;
}

// The Protocol Info characteristic of the OSSM's RAD BLE service.
constexpr const char *kProtocolInfoUuid =
    "522B443A-4F53-534D-0002-420BADBABE69";

}  // namespace ossm_link
