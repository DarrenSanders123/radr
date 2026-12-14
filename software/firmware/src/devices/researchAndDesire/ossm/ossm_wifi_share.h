#pragma once

#include <string>

// Sharing this remote's Wi-Fi with an OSSM. The value written to the OSSM's
// pairing characteristic holds the network password, so the remote sends it
// only when the person holding it presses Share Wi-Fi (state/machine.h),
// never on connecting or on joining a network itself.
namespace ossm_wifi_share {

// The OSSM keeps everything after the first ';' as the password, so a
// network name with a ';' cannot be sent. Otherwise the limits the OSSM
// checks: an 802.11 name of 1 to 32 bytes and a WPA passphrase of 8 to 63
// characters, or none for an open network.
inline bool canSend(const std::string &ssid, const std::string &password) {
    if (ssid.empty() || ssid.size() > 32) return false;
    if (ssid.find(';') != std::string::npos) return false;
    if (!password.empty() && (password.size() < 8 || password.size() > 63))
        return false;
    return true;
}

// The pairing characteristic write "9;SSID;PASSWORD", or "" when the
// network cannot be sent (canSend).
inline std::string pairingWrite(const std::string &ssid,
                                const std::string &password) {
    if (!canSend(ssid, password)) return "";
    return "9;" + ssid + ";" + password;
}

}  // namespace ossm_wifi_share
