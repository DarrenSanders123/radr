// Runs the RADR's own update verifier and installer on the host.
//
// FirmwareProvenance.h and FirmwareUpdateRuntime.h are compiled unchanged,
// except that test_response.py swaps the staging release key for a key it
// makes for one run. ES256 and SHA-256 are OpenSSL (mocks/mbedtls); flash,
// NVS and HTTPS are the recording stand-ins in mocks/.
//
//   fixture stage <cases.json>  verifies each offered update with
//                               provenance::stageUpdate and prints one JSON
//                               line per case
//   fixture install             checks installSignedArtifact against the
//                               signed hash, size and every hashing error

#include <ArduinoJson.h>

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "FirmwareProvenance.h"
#include "FirmwareUpdateRuntime.h"

namespace {

const char *refusalName(firmware::UpdateRefusal refusal) {
    switch (refusal) {
        case firmware::UpdateRefusal::NONE:
            return "NONE";
        case firmware::UpdateRefusal::MISSING_PROVENANCE:
            return "MISSING_PROVENANCE";
        case firmware::UpdateRefusal::INVALID_PROVENANCE:
            return "INVALID_PROVENANCE";
        case firmware::UpdateRefusal::RELEASE_MISMATCH:
            return "RELEASE_MISMATCH";
        case firmware::UpdateRefusal::UNSIGNED_ARTIFACT:
            return "UNSIGNED_ARTIFACT";
        case firmware::UpdateRefusal::WRONG_HARDWARE:
            return "WRONG_HARDWARE";
    }
    return "UNKNOWN";
}

int stage(const char *path) {
    std::ifstream file(path);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    JsonDocument cases;
    if (deserializeJson(cases, text)) {
        std::cerr << "unreadable cases file\n";
        return 2;
    }
    for (JsonObjectConst item : cases.as<JsonArrayConst>()) {
        firmware::Decision decision;
        decision.shouldUpdate = item["shouldUpdate"] | true;
        decision.reportedTrack = item["reportedTrack"] | "staging";
        decision.assignedTrack = item["assignedTrack"] | "staging";
        decision.currentVersion = item["currentVersion"] | "1.0.42";
        decision.nextHopVersion = item["nextHopVersion"] | "";
        decision.buildSha = item["buildSha"] | "";
        decision.kind = item["kind"] | "firmware";
        decision.provenance = item["token"] | "";
        for (JsonObjectConst artifact : item["artifacts"].as<JsonArrayConst>()) {
            firmware::Artifact &offered =
                decision.artifacts[decision.artifactCount++];
            offered.role = artifact["role"] | "";
            offered.url = artifact["url"] | "";
            offered.sha256 = artifact["sha256"] | "";
            offered.sizeBytes = artifact["sizeBytes"] | std::uint32_t{0};
            offered.installOrder = artifact["installOrder"] | 0;
        }
        firmware::DeviceReport running;
        running.deviceType = item["deviceType"] | "radr";
        running.reportedTrack = decision.reportedTrack;
        running.currentVersion = decision.currentVersion;
        running.currentBuild = item["currentBuild"] | "fedcba9876543210";
        running.firmwareHash = std::string(64, '9');

        fixturePreferences.clear();
        firmware::SignedRelease signedRelease;
        signedRelease.applicationSha256 = "left over from an earlier check";
        const auto refusal = firmware::provenance::stageUpdate(
            running, decision, item["hardwareVariant"] | "default",
            signedRelease);

        JsonDocument result;
        result["name"] = item["name"];
        result["refusal"] = refusalName(refusal);
        const auto pending = fixturePreferences.find("pending");
        result["pending"] = pending != fixturePreferences.end() &&
                            pending->second == decision.provenance;
        result["stored"] = fixturePreferences.size();
        result["track"] = signedRelease.track;
        result["deviceType"] = signedRelease.deviceType;
        result["hardwareVariant"] = signedRelease.hardwareVariant;
        result["version"] = signedRelease.version;
        result["applicationSha256"] = signedRelease.applicationSha256;
        result["applicationSizeBytes"] = signedRelease.applicationSizeBytes;
        result["filesystemSha256"] = signedRelease.filesystemSha256;
        result["filesystemSizeBytes"] = signedRelease.filesystemSizeBytes;
        serializeJson(result, std::cout);
        std::cout << '\n';
    }
    return 0;
}

std::string hexSha256(const std::string &bytes) {
    unsigned char digest[32] = {};
    const int result = mbedtls_sha256_ret(
        reinterpret_cast<const unsigned char *>(bytes.data()), bytes.size(),
        digest, 0);
    assert(result == 0);
    (void)result;
    return firmware::sha256Hex(digest);
}

struct InstallRun {
    bool installed = false;
    std::string error;
};

InstallRun install(const firmware::Artifact &artifact,
                   const std::string &signedSha256,
                   std::uint32_t signedSizeBytes, int command = U_FLASH) {
    Update = UpdateMock{};
    httpServer.initCalls = 0;
    String error;
    InstallRun run;
    run.installed = firmware::installSignedArtifact(artifact, signedSha256,
                                                    signedSizeBytes, command,
                                                    error);
    run.error = error.c_str();
    return run;
}

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " #condition "\n"; \
            return 1;                                                     \
        }                                                                 \
    } while (0)

int installChecks() {
    std::string image(10000, '\0');
    for (std::size_t index = 0; index < image.size(); ++index) {
        image[index] = static_cast<char>((index * 7 + 3) & 0xff);
    }
    const std::string signedSha256 = hexSha256(image);
    const auto signedSize = static_cast<std::uint32_t>(image.size());
    firmware::Artifact artifact;
    artifact.role = "application";
    artifact.url =
        "https://meuaxbjzqrszxdvmacug.supabase.co/storage/v1/object/public/"
        "radr-firmware/releases/1.0.43/firmware.bin";
    artifact.sha256 = signedSha256;
    artifact.sizeBytes = signedSize;
    int checks = 0;

    // The signed image is written whole and finalized.
    httpServer = HttpServerMock{};
    httpServer.body = image;
    auto run = install(artifact, signedSha256, signedSize);
    CHECK(run.installed && run.error.empty());
    CHECK(Update.endCalls == 1 && Update.abortCalls == 0);
    CHECK(std::string(Update.staged.begin(), Update.staged.end()) == image);
    CHECK(httpServer.lastUrl == artifact.url);
    ++checks;

    // The filesystem image goes to the filesystem partition.
    run = install(artifact, signedSha256, signedSize, U_SPIFFS);
    CHECK(run.installed && Update.command == U_SPIFFS);
    ++checks;

    // An offered image that is not the signed one is refused before any
    // connection is made.
    auto otherImage = artifact;
    otherImage.sha256 = std::string(64, 'a');
    run = install(otherImage, signedSha256, signedSize);
    CHECK(!run.installed && httpServer.initCalls == 0 && Update.beginCalls == 0);
    CHECK(run.error == "image is not the signed image");
    auto otherSize = artifact;
    otherSize.sizeBytes = signedSize + 1;
    run = install(otherSize, signedSha256, signedSize);
    CHECK(!run.installed && httpServer.initCalls == 0);
    run = install(artifact, "", 0);
    CHECK(!run.installed && httpServer.initCalls == 0);
    run = install(artifact, signedSha256, 0);
    CHECK(!run.installed && httpServer.initCalls == 0);
    run = install(artifact, signedSha256.substr(1) + "z", signedSize);
    CHECK(!run.installed && httpServer.initCalls == 0);
    checks += 5;

    // Downloaded bytes that are not the signed image are never finalized.
    std::string altered = image;
    altered[5000] ^= 0x01;
    httpServer.body = altered;
    run = install(artifact, signedSha256, signedSize);
    CHECK(!run.installed && run.error == "artifact SHA-256 mismatch");
    CHECK(Update.abortCalls == 1 && Update.endCalls == 0);
    ++checks;

    // A short or long download is refused, with or without a length header.
    for (const bool sendLength : {true, false}) {
        httpServer.sendContentLength = sendLength;
        httpServer.body = image.substr(0, image.size() - 1);
        run = install(artifact, signedSha256, signedSize);
        CHECK(!run.installed && Update.endCalls == 0);
        httpServer.body = image + "x";
        run = install(artifact, signedSha256, signedSize);
        CHECK(!run.installed && Update.endCalls == 0);
        checks += 2;
    }
    httpServer.sendContentLength = true;
    httpServer.body = image;

    // A hashing error fails the install instead of comparing a partial or
    // empty digest.
    for (int step = 0; step < 3; ++step) {
        sha256Failures = Sha256Failures{};
        if (step == 0) sha256Failures.starts = true;
        if (step == 1) sha256Failures.update = true;
        if (step == 2) sha256Failures.finish = true;
        run = install(artifact, signedSha256, signedSize);
        CHECK(!run.installed);
        CHECK(run.error == "artifact SHA-256 could not be computed");
        CHECK(Update.abortCalls == 1 && Update.endCalls == 0);
        ++checks;
    }
    sha256Failures = Sha256Failures{};

    // HTTP errors and a flash that cannot be finalized are failures too.
    httpServer.status = 404;
    run = install(artifact, signedSha256, signedSize);
    CHECK(!run.installed && Update.beginCalls == 0);
    httpServer.status = 200;
    run = install(artifact, signedSha256, signedSize);
    CHECK(run.installed);
    Update.endOk = false;
    {
        String error;
        CHECK(!firmware::installSignedArtifact(artifact, signedSha256,
                                               signedSize, U_FLASH, error));
    }
    checks += 3;

    std::cout << "installer checks passed: " << checks << '\n';
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    if (argc == 3 && std::string(argv[1]) == "stage") return stage(argv[2]);
    if (argc == 2 && std::string(argv[1]) == "install") return installChecks();
    std::cerr << "usage: fixture stage <cases.json> | fixture install\n";
    return 2;
}
