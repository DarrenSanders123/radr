#ifndef BUTTPLUGIO_DRIVEN_PROTOCOLS_H
#define BUTTPLUGIO_DRIVEN_PROTOCOLS_H

#include <ArduinoJson.h>

#include <cstddef>
#include <cstring>

// Which Buttplug protocol files the remote offers devices for. Pure, covered
// natively by test/test_peripheral_data against the shipped data/.
namespace buttplug {

// Every Buttplug device is driven by LovenseDevice, which speaks only
// Lovense's own text commands ("DeviceType;", "Vibrate:n;") on the protocol's
// "tx" and "rx" characteristics. Devices of the other protocol files in
// data/protocols use other command sets, so they are not listed. A protocol
// file is added here together with a driver for it.
constexpr const char *DRIVEN_PROTOCOL_FILES[] = {
    "/protocols/lovense.json",
};
constexpr std::size_t DRIVEN_PROTOCOL_COUNT =
    sizeof(DRIVEN_PROTOCOL_FILES) / sizeof(DRIVEN_PROTOCOL_FILES[0]);

// Index of `file` in DRIVEN_PROTOCOL_FILES, -1 when it is not driven.
inline int drivenProtocolIndex(const char *file) {
    if (file == nullptr) return -1;
    for (std::size_t index = 0; index < DRIVEN_PROTOCOL_COUNT; ++index) {
        if (std::strcmp(file, DRIVEN_PROTOCOL_FILES[index]) == 0)
            return static_cast<int>(index);
    }
    return -1;
}

// The first driven protocol among the files registry.json lists for a
// service UUID, -1 for none.
inline int drivenProtocolFor(JsonArrayConst files) {
    for (JsonVariantConst file : files) {
        if (!file.is<const char *>()) continue;
        const int index = drivenProtocolIndex(file.as<const char *>());
        if (index >= 0) return index;
    }
    return -1;
}

}  // namespace buttplug

#endif  // BUTTPLUGIO_DRIVEN_PROTOCOLS_H
