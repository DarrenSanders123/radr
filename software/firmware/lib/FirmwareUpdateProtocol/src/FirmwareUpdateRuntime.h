#pragma once

#include "FirmwareUpdateProtocol.h"
#include "FirmwareProvenance.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <Update.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <mbedtls/sha256.h>

#if defined(FIRMWARE_USE_IDF_CRT_BUNDLE)
extern "C" esp_err_t esp_crt_bundle_attach(void *configuration);
#define FIRMWARE_CRT_BUNDLE_ATTACH esp_crt_bundle_attach
#else
#define FIRMWARE_CRT_BUNDLE_ATTACH arduino_esp_crt_bundle_attach
#endif

namespace firmware {

inline bool postCheck(const char *apiBaseUrl, const DeviceReport &report,
                      Decision &decision, String &error) {
    String url = apiBaseUrl;
    if (url.endsWith("/")) url.remove(url.length() - 1);
    url += "/api/firmware/v1/check";
    const std::string body = serializeReport(report);

    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 30000;
    config.buffer_size = 4096;
    config.buffer_size_tx = 2048;
    config.crt_bundle_attach = FIRMWARE_CRT_BUNDLE_ATTACH;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        error = "failed to initialize HTTPS client";
        return false;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Accept-Encoding", "identity");
    esp_http_client_set_header(client, "X-RAD-Firmware-Provenance-Capability",
                               "1");
    if (!report.firmwareProvenance.empty()) {
        const std::string provenanceId =
            provenance::tokenId(report.firmwareProvenance);
        esp_http_client_set_header(client, "X-RAD-Firmware-Provenance",
                                   report.firmwareProvenance.c_str());
        if (!provenanceId.empty()) {
            esp_http_client_set_header(client, "X-RAD-Firmware-Provenance-ID",
                                       provenanceId.c_str());
        }
    }
    if (!report.firmwareHash.empty())
        esp_http_client_set_header(client, "X-RAD-Firmware-Image-SHA256",
                                   report.firmwareHash.c_str());

    bool success = false;
    const esp_err_t openResult = esp_http_client_open(client, body.size());
    if (openResult != ESP_OK) {
        error = "firmware check connection failed: " +
                String(esp_err_to_name(openResult));
    } else if (esp_http_client_write(client, body.data(), body.size()) !=
               static_cast<int>(body.size())) {
        error = "firmware check request write failed";
    } else {
        esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        String response;
        char buffer[512];
        int read = 0;
        while ((read = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
            if (response.length() + read > 32768) {
                error = "firmware response is too large";
                response.clear();
                break;
            }
            response.concat(buffer, read);
        }
        if (status != 200) {
            error = "firmware check returned HTTP " + String(status);
        } else if (!response.isEmpty()) {
            std::string parseError;
            success = parseDecision(response.c_str(), report.deviceType,
                                    decision, parseError);
            if (!success) error = parseError.c_str();
        }
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    if (success && !decisionMatchesReport(report, decision)) {
        error = "firmware response does not match device report";
        return false;
    }
    return success;
}

inline std::string sha256Hex(const unsigned char digest[32]) {
    static const char HEX_DIGITS[] = "0123456789abcdef";
    std::string output(64, '0');
    for (std::size_t index = 0; index < 32; ++index) {
        output[index * 2] = HEX_DIGITS[(digest[index] >> 4) & 0x0f];
        output[index * 2 + 1] = HEX_DIGITS[digest[index] & 0x0f];
    }
    return output;
}

// Called with (bytes written so far, total bytes) while an artifact downloads.
// Null by default; the device sets it to log or show progress.
inline void (*installProgressHook)(std::uint32_t, std::uint32_t) = nullptr;

// Streams one image from `url` into the partition `updateCommand` selects and
// keeps it only when exactly `expectedSizeBytes` bytes arrived and their
// SHA-256 is `expectedSha256`. Anything else, a hashing error included,
// aborts the write and the running firmware stays selected.
inline bool streamVerifiedImage(const std::string &url,
                                const std::string &expectedSha256,
                                std::uint32_t expectedSizeBytes,
                                int updateCommand, String &error) {
    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = 60000;
    config.buffer_size = 4096;
    config.crt_bundle_attach = FIRMWARE_CRT_BUNDLE_ATTACH;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
        error = "failed to initialize artifact HTTPS client";
        return false;
    }
    esp_http_client_set_header(client, "Accept-Encoding", "identity");

    bool success = false;
    const esp_err_t openResult = esp_http_client_open(client, 0);
    if (openResult != ESP_OK) {
        error =
            "artifact connection failed: " + String(esp_err_to_name(openResult));
    } else {
        const auto contentLength = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        if (status != 200) {
            error = "artifact returned HTTP " + String(status);
        } else if (contentLength >= 0 &&
                   static_cast<std::uint64_t>(contentLength) !=
                       expectedSizeBytes) {
            error = "artifact content length mismatch";
        } else if (!Update.begin(expectedSizeBytes, updateCommand)) {
            error = "update partition rejected artifact";
        } else {
            mbedtls_sha256_context sha;
            mbedtls_sha256_init(&sha);
            bool hashOk = mbedtls_sha256_starts_ret(&sha, 0) == 0;
            std::uint32_t total = 0;
            unsigned char buffer[4096];
            int read = 0;
            bool streamOk = hashOk;
            while (streamOk &&
                   (read = esp_http_client_read(
                        client, reinterpret_cast<char *>(buffer),
                        sizeof(buffer))) > 0) {
                if (total + read > expectedSizeBytes ||
                    Update.write(buffer, read) != static_cast<std::size_t>(read)) {
                    streamOk = false;
                    error = "artifact write failed";
                    break;
                }
                if (mbedtls_sha256_update_ret(&sha, buffer, read) != 0) {
                    hashOk = false;
                    streamOk = false;
                    break;
                }
                total += read;
                if (installProgressHook != nullptr) {
                    installProgressHook(total, expectedSizeBytes);
                }
            }
            unsigned char digest[32] = {};
            if (hashOk && mbedtls_sha256_finish_ret(&sha, digest) != 0) {
                hashOk = false;
            }
            mbedtls_sha256_free(&sha);

            if (!hashOk) {
                error = "artifact SHA-256 could not be computed";
                Update.abort();
            } else if (!streamOk || read < 0 || total != expectedSizeBytes) {
                if (error.isEmpty()) error = "artifact download was incomplete";
                Update.abort();
            } else if (sha256Hex(digest) != expectedSha256) {
                error = "artifact SHA-256 mismatch";
                Update.abort();
            } else if (!Update.end(true)) {
                error = "artifact finalization failed";
            } else {
                success = true;
            }
        }
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return success;
}

// Installs one image of an offer whose provenance verified
// (provenance::stageUpdate). `signedSha256` and `signedSizeBytes` are the
// values the signature vouches for, never the answer's: an offered image that
// differs from them is refused before anything is downloaded, and the
// download is checked against them.
inline bool installSignedArtifact(const Artifact &artifact,
                                  const std::string &signedSha256,
                                  std::uint32_t signedSizeBytes,
                                  int updateCommand, String &error) {
    if (!isSha256(signedSha256) || signedSizeBytes == 0 ||
        artifact.sha256 != signedSha256 ||
        artifact.sizeBytes != signedSizeBytes) {
        error = "image is not the signed image";
        return false;
    }
    return streamVerifiedImage(artifact.url, signedSha256, signedSizeBytes,
                               updateCommand, error);
}

}  // namespace firmware

#endif
