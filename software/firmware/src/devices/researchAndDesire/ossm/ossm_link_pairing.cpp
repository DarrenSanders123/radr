#include "ossm_link_pairing.h"

#include <esp_log.h>

#include "services/linkPairing.h"
#include "services/rad_ble.h"

namespace ossm_link {
namespace {
const char *TAG = "OSSM_LINK";
}  // namespace

Security readSecurity(NimBLERemoteService *service) {
    if (service == nullptr) return Security::Unknown;
    NimBLERemoteCharacteristic *info =
        service->getCharacteristic(NimBLEUUID(kProtocolInfoUuid));
    if (info == nullptr || !info->canRead()) return Security::Unknown;
    // One retry: a read that fails while the link settles must not make a
    // Paired OSSM look like one without Protocol Info.
    for (int attempt = 0; attempt < 2; ++attempt) {
        const NimBLEAttValue value = info->readValue();
        if (value.size() > 0) {
            return parseSecurity(reinterpret_cast<const char *>(value.data()),
                                 value.size());
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    ESP_LOGW(TAG, "Could not read the OSSM's Protocol Info");
    return Security::Unknown;
}

bool isCodePaired(NimBLEClient *client) {
    if (client == nullptr || !client->isConnected()) return false;
    const NimBLEConnInfo info = client->getConnInfo();
    return maySendWifiPassword(Security::Paired, info.isEncrypted(),
                               info.isAuthenticated(), info.getSecKeySize());
}

bool encryptOrPair(NimBLEClient *client, bool &codeAsked) {
    codeAsked = false;
    if (client == nullptr) return false;
    linkPairing::begin();
    bool secured;
    {
        // NimBLE has one set of pairing parameters for both roles: this
        // makes the remote a keyboard-only central (MITM, bonding, Secure
        // Connections) and restores its server's parameters afterwards.
        radble::CentralPairingScope scope(radBleServer);
        secured = client->secureConnection();
    }
    codeAsked = linkPairing::end();
    const bool paired = secured && isCodePaired(client);
    ESP_LOGI(TAG, "Link %s (code asked: %s)",
             paired ? "code-paired" : "not code-paired",
             codeAsked ? "yes" : "no");
    return paired;
}

}  // namespace ossm_link
