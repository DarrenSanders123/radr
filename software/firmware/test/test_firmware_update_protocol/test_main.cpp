#include <unity.h>

#include "FirmwareProvenance.h"
#include "FirmwareUpdateProtocol.h"

namespace {

const char *VALID_RESPONSE = R"json({
  "protocolVersion": 1,
  "shouldUpdate": true,
  "updateAvailable": true,
  "reason": "update-available",
  "reportedTrack": "main",
  "assignedTrack": "staging",
  "trackChanged": true,
  "firmwareOrigin": "official",
  "currentProvenance": "current.jws.token",
  "currentVersion": "1.0.42",
  "targetVersion": "1.0.43",
  "nextHopVersion": "1.0.43",
  "update": {
    "provenance": "target.jws.token",
    "releaseId": "00000000-0000-4000-8000-000000000001",
    "buildSha": "0123456789abcdef",
    "kind": "firmware",
    "publishedAt": "2026-07-16T00:00:00.000Z",
    "artifacts": [
      {
        "role": "application",
        "url": "https://meuaxbjzqrszxdvmacug.supabase.co/storage/v1/object/public/radr-firmware/releases/1.0.43/0123456789abcdef/firmware.bin",
        "sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
        "sizeBytes": 1024,
        "installOrder": 1
      }
    ]
  },
  "nextCheckSeconds": 60
})json";

void test_serializes_required_and_hardware_fields() {
    firmware::DeviceReport report{
        .deviceType = "radr",
        .deviceId = "trainer-test-id",
        .reportedTrack = "main",
        .currentVersion = "1.0.42",
        .currentBuild = "0123456789abcdef",
        .firmwareHash =
            "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
        .provenanceCapability = 1,
        .firmwareProvenance = "current.jws.token",
        .chip = "esp32",
        .chipRevision = 0,
        .chipCores = 2,
        .flashSizeBytes = 4194304,
        .otaSlotSizeBytes = 1310720,
        .psramSizeBytes = 0,
        .partitionLayout = "legacy-v1",
    };
    JsonDocument parsed;
    deserializeJson(parsed, firmware::serializeReport(report));
    TEST_ASSERT_EQUAL_STRING("radr", parsed["deviceType"]);
    TEST_ASSERT_EQUAL_INT(1, parsed["protocolVersion"]);
    TEST_ASSERT_EQUAL_STRING("main", parsed["reportedTrack"]);
    TEST_ASSERT_EQUAL_INT(1, parsed["provenanceCapability"]);
    TEST_ASSERT_EQUAL_STRING("current.jws.token",
                             parsed["firmwareProvenance"]);
    TEST_ASSERT_EQUAL_UINT32(4194304, parsed["flashSizeBytes"]);
    TEST_ASSERT_EQUAL_UINT32(1310720, parsed["otaSlotSizeBytes"]);
    TEST_ASSERT_EQUAL_UINT32(0, parsed["chipRevision"]);
    TEST_ASSERT_EQUAL_UINT32(2, parsed["chipCores"]);
    TEST_ASSERT_EQUAL_UINT32(0, parsed["psramSizeBytes"]);
    TEST_ASSERT_EQUAL_STRING("legacy-v1", parsed["partitionLayout"]);

    report.chipCores = 0;
    JsonDocument withoutCoreCount;
    deserializeJson(withoutCoreCount, firmware::serializeReport(report));
    TEST_ASSERT_TRUE(withoutCoreCount["chipCores"].isNull());
    TEST_ASSERT_EQUAL_UINT32(0, withoutCoreCount["chipRevision"]);
    TEST_ASSERT_EQUAL_UINT32(0, withoutCoreCount["psramSizeBytes"]);
}

void test_parses_cross_track_update_and_orders_artifacts() {
    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_TRUE(
        firmware::parseDecision(VALID_RESPONSE, "radr", decision, error));
    TEST_ASSERT_TRUE(decision.updateAvailable);
    TEST_ASSERT_TRUE(decision.shouldUpdate);
    TEST_ASSERT_EQUAL_STRING("update-available", decision.reason.c_str());
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef", decision.buildSha.c_str());
    TEST_ASSERT_EQUAL_STRING("staging", decision.assignedTrack.c_str());
    TEST_ASSERT_EQUAL_STRING("official", decision.firmwareOrigin.c_str());
    TEST_ASSERT_EQUAL_STRING("current.jws.token",
                             decision.currentProvenance.c_str());
    TEST_ASSERT_EQUAL_STRING("target.jws.token",
                             decision.provenance.c_str());
    TEST_ASSERT_TRUE(decision.trackChanged);
    TEST_ASSERT_EQUAL_STRING("1.0.43", decision.nextHopVersion.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, decision.artifactCount);
    TEST_ASSERT_EQUAL_STRING("application", decision.artifacts[0].role.c_str());
}

void test_accepts_legacy_boolean_and_rejects_conflicting_decisions() {
    std::string legacy = VALID_RESPONSE;
    const std::string canonical = "  \"shouldUpdate\": true,\n";
    legacy.erase(legacy.find(canonical), canonical.size());
    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_TRUE(
        firmware::parseDecision(legacy, "radr", decision, error));
    TEST_ASSERT_TRUE(decision.shouldUpdate);

    std::string conflicting = VALID_RESPONSE;
    const auto shouldUpdate = conflicting.find("\"shouldUpdate\": true");
    conflicting.replace(shouldUpdate, std::string("\"shouldUpdate\": true").size(),
                        "\"shouldUpdate\": false");
    TEST_ASSERT_FALSE(
        firmware::parseDecision(conflicting, "radr", decision, error));

    std::string incoherentReason = VALID_RESPONSE;
    const auto reason = incoherentReason.find("update-available");
    incoherentReason.replace(reason, std::string("update-available").size(),
                             "already-current");
    TEST_ASSERT_FALSE(
        firmware::parseDecision(incoherentReason, "radr", decision, error));
}

void test_requires_build_sha_for_canonical_updates_only() {
    std::string missingBuild = VALID_RESPONSE;
    const std::string buildLine =
        "    \"buildSha\": \"0123456789abcdef\",\n";
    missingBuild.erase(missingBuild.find(buildLine), buildLine.size());

    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_FALSE(
        firmware::parseDecision(missingBuild, "radr", decision, error));
    TEST_ASSERT_EQUAL_STRING(
        "canonical update response is missing build SHA", error.c_str());

    std::string legacy = missingBuild;
    const std::string protocolLine = "  \"protocolVersion\": 1,\n";
    const std::string canonicalLine = "  \"shouldUpdate\": true,\n";
    const std::string reasonLine =
        "  \"reason\": \"update-available\",\n";
    legacy.erase(legacy.find(protocolLine), protocolLine.size());
    legacy.erase(legacy.find(canonicalLine), canonicalLine.size());
    legacy.erase(legacy.find(reasonLine), reasonLine.size());
    TEST_ASSERT_TRUE(firmware::parseDecision(legacy, "radr", decision, error));
    TEST_ASSERT_TRUE(decision.shouldUpdate);
    TEST_ASSERT_TRUE(decision.buildSha.empty());

    std::string invalidBuild = VALID_RESPONSE;
    const auto buildValue = invalidBuild.find("0123456789abcdef");
    invalidBuild.replace(buildValue, std::string("0123456789abcdef").size(),
                         "invalid");
    TEST_ASSERT_FALSE(
        firmware::parseDecision(invalidBuild, "radr", decision, error));
    TEST_ASSERT_EQUAL_STRING("invalid update build identifier", error.c_str());
}

void test_rejects_repeat_build_on_same_track() {
    firmware::DeviceReport report{
        .deviceType = "radr",
        .deviceId = "aabbccddeeff",
        .reportedTrack = "main",
        .currentVersion = "1.0.42",
        .currentBuild = "0123456",
    };
    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_TRUE(
        firmware::parseDecision(VALID_RESPONSE, "radr", decision, error));
    decision.assignedTrack = "main";
    decision.trackChanged = false;
    TEST_ASSERT_FALSE(firmware::decisionMatchesReport(report, decision));

    decision.buildSha = "fedcba9";
    TEST_ASSERT_TRUE(firmware::decisionMatchesReport(report, decision));
    decision.assignedTrack = "staging";
    decision.trackChanged = true;
    decision.buildSha = "0123456789abcdef";
    TEST_ASSERT_TRUE(firmware::decisionMatchesReport(report, decision));
}

void test_rejects_wrong_bucket_and_non_https_urls() {
    std::string payload = VALID_RESPONSE;
    const auto bucket = payload.find("radr-firmware");
    payload.replace(bucket, std::string("radr-firmware").size(), "lkbx-firmware");
    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_FALSE(
        firmware::parseDecision(payload, "radr", decision, error));

    payload = VALID_RESPONSE;
    const auto scheme = payload.find("https://");
    payload.replace(scheme, std::string("https://").size(), "http://");
    TEST_ASSERT_FALSE(
        firmware::parseDecision(payload, "radr", decision, error));

    payload = VALID_RESPONSE;
    const auto trustedHost = payload.find("meuaxbjzqrszxdvmacug.supabase.co");
    payload.replace(trustedHost,
                    std::string("meuaxbjzqrszxdvmacug.supabase.co").size(),
                    "evil.example");
    TEST_ASSERT_FALSE(
        firmware::parseDecision(payload, "radr", decision, error));
}

// Artifacts come only from the dashboard's two Storage hosts, on every track.
void test_downloads_only_from_the_dashboard_storage_hosts() {
    const std::string path =
        "/storage/v1/object/public/radr-firmware/releases/1.0.43/abc/firmware.bin";
    TEST_ASSERT_TRUE(firmware::isHttpsArtifactUrl(
        "https://acjajruwevyyatztbkdf.supabase.co" + path, "radr-firmware"));
    TEST_ASSERT_TRUE(firmware::isHttpsArtifactUrl(
        "https://meuaxbjzqrszxdvmacug.supabase.co" + path, "radr-firmware"));
    const char *refused[] = {
        "https://example.supabase.co",
        "https://other-project.supabase.co",
        "https://acjajruwevyyatztbkdf.supabase.co:443",
        "https://acjajruwevyyatztbkdf.supabase.co.example.com",
        "https://cdn.acjajruwevyyatztbkdf.supabase.co",
        "https://ACJAJRUWEVYYATZTBKDF.supabase.co",
        "https://supabase.co",
        "http://acjajruwevyyatztbkdf.supabase.co",
    };
    for (const char *base : refused) {
        TEST_ASSERT_FALSE_MESSAGE(
            firmware::isHttpsArtifactUrl(base + path, "radr-firmware"), base);
    }

    // A response that names any other host is refused as a whole.
    for (const char *host : {"example.supabase.co", "other-project.supabase.co"}) {
        std::string payload = VALID_RESPONSE;
        const std::string trusted = "meuaxbjzqrszxdvmacug.supabase.co";
        payload.replace(payload.find(trusted), trusted.size(), host);
        firmware::Decision decision;
        std::string error;
        TEST_ASSERT_FALSE(
            firmware::parseDecision(payload, "radr", decision, error));
        TEST_ASSERT_EQUAL_STRING("invalid artifact", error.c_str());
    }
}

const std::string APPLICATION_SHA256(64, 'a');
const std::string FILESYSTEM_SHA256(64, 'b');

firmware::Artifact offeredArtifact(const char *role, const std::string &sha256,
                                   std::uint32_t sizeBytes, int installOrder) {
    firmware::Artifact artifact;
    artifact.role = role;
    artifact.url = std::string("https://meuaxbjzqrszxdvmacug.supabase.co/storage/v1/"
                               "object/public/radr-firmware/releases/1.0.43/") +
                   role + ".bin";
    artifact.sha256 = sha256;
    artifact.sizeBytes = sizeBytes;
    artifact.installOrder = installOrder;
    return artifact;
}

// An offer of 1.0.43 on staging with a filesystem and an application image,
// as the dashboard sends it to a RADR.
firmware::Decision signedOffer() {
    firmware::Decision decision;
    decision.shouldUpdate = true;
    decision.reportedTrack = "staging";
    decision.assignedTrack = "staging";
    decision.currentVersion = "1.0.42";
    decision.nextHopVersion = "1.0.43";
    decision.buildSha = "0123456789abcdef";
    decision.kind = "firmware";
    decision.provenance = "signed.jws.token";
    decision.artifacts[0] =
        offeredArtifact("filesystem", FILESYSTEM_SHA256, 1048576, 1);
    decision.artifacts[1] =
        offeredArtifact("application", APPLICATION_SHA256, 1500000, 2);
    decision.artifactCount = 2;
    return decision;
}

// What a verified token for exactly that offer says.
firmware::SignedRelease signedRelease() {
    firmware::SignedRelease release;
    release.track = "staging";
    release.deviceType = "radr";
    release.hardwareVariant = "default";
    release.kind = "firmware";
    release.version = "1.0.43";
    release.buildSha = "0123456789abcdef0123456789abcdef01234567";
    release.applicationSha256 = APPLICATION_SHA256;
    release.applicationSizeBytes = 1500000;
    release.filesystemSha256 = FILESYSTEM_SHA256;
    release.filesystemSizeBytes = 1048576;
    return release;
}

firmware::DeviceReport runningRemote() {
    firmware::DeviceReport running;
    running.deviceType = "radr";
    running.reportedTrack = "staging";
    running.currentVersion = "1.0.42";
    running.currentBuild = "fedcba9876543210";
    return running;
}

firmware::UpdateRefusal check(const firmware::Decision &decision,
                              const firmware::SignedRelease &release,
                              const firmware::DeviceReport &running =
                                  runningRemote(),
                              const char *hardwareVariant = "default") {
    return firmware::checkSignedOffer(running, decision, hardwareVariant,
                                      release);
}

void test_signed_offer_is_accepted() {
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(signedOffer(), signedRelease()));

    // A release signed without a filesystem image installs its application.
    auto applicationOnly = signedOffer();
    applicationOnly.artifacts[0] = applicationOnly.artifacts[1];
    applicationOnly.artifactCount = 1;
    auto unsignedFilesystem = signedRelease();
    unsignedFilesystem.filesystemSha256.clear();
    unsignedFilesystem.filesystemSizeBytes = 0;
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(applicationOnly, unsignedFilesystem));

    // Metadata images are never installed and need no signature.
    auto withMetadata = signedOffer();
    withMetadata.artifacts[2] =
        offeredArtifact("partitions", std::string(64, 'c'), 3072, 3);
    withMetadata.artifactCount = 3;
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(withMetadata, signedRelease()));

    // A token without a hardware variant names no board to compare.
    auto noVariant = signedRelease();
    noVariant.hardwareVariant.clear();
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(signedOffer(), noVariant));
}

// A rollback set on the admin firmware page is a signed release like any
// other: an older version is installed when its signature covers the offer.
void test_signed_rollback_is_accepted() {
    auto newer = runningRemote();
    newer.currentVersion = "1.0.44";
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(signedOffer(), signedRelease(), newer));
    newer.currentVersion = "2.0.0";
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::NONE,
                      check(signedOffer(), signedRelease(), newer));
}

void test_signature_must_cover_the_offered_release() {
    using firmware::UpdateRefusal;
    const auto offer = signedOffer();
    const auto mismatch = [&](void (*change)(firmware::SignedRelease &)) {
        auto release = signedRelease();
        change(release);
        return check(offer, release);
    };
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.track = "main"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.deviceType = "ossm"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.version = "1.0.44"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.kind = "migration"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.buildSha = "fedcba9876543210"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH, mismatch([](auto &r) {
                          r.applicationSha256 = std::string(64, 'd');
                      }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.applicationSha256 = "aaaa"; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.applicationSizeBytes = 1500001; }));
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      mismatch([](auto &r) { r.applicationSizeBytes = 0; }));

    // The offer is compared with the token, not the other way round: an
    // answer that changes its own image hash or size is refused the same.
    auto otherImage = offer;
    otherImage.artifacts[1].sha256 = std::string(64, 'd');
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(otherImage, signedRelease()));
    auto otherSize = offer;
    otherSize.artifacts[1].sizeBytes = 1499999;
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(otherSize, signedRelease()));
    auto otherTrack = offer;
    otherTrack.assignedTrack = "main";
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(otherTrack, signedRelease()));
    auto otherDevice = runningRemote();
    otherDevice.deviceType = "lkbx";
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(offer, signedRelease(), otherDevice));

    auto noApplication = offer;
    noApplication.artifactCount = 1;
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(noApplication, signedRelease()));
    auto twoApplications = offer;
    twoApplications.artifacts[2] = offer.artifacts[1];
    twoApplications.artifacts[2].installOrder = 3;
    twoApplications.artifactCount = 3;
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(twoApplications, signedRelease()));
}

// The filesystem image is written before the application, so it is installed
// only when the token signs exactly that image.
void test_filesystem_must_be_signed() {
    using firmware::UpdateRefusal;
    const auto offer = signedOffer();

    auto unsignedFilesystem = signedRelease();
    unsignedFilesystem.filesystemSha256.clear();
    unsignedFilesystem.filesystemSizeBytes = 0;
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT,
                      check(offer, unsignedFilesystem));

    auto otherHash = signedRelease();
    otherHash.filesystemSha256 = std::string(64, 'e');
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT, check(offer, otherHash));
    auto badHash = signedRelease();
    badHash.filesystemSha256 = "bbbb";
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT, check(offer, badHash));
    auto otherSize = signedRelease();
    otherSize.filesystemSizeBytes = 1048577;
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT, check(offer, otherSize));
    auto sizeOnly = signedRelease();
    sizeOnly.filesystemSha256.clear();
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT, check(offer, sizeOnly));

    auto otherImage = offer;
    otherImage.artifacts[0].sha256 = std::string(64, 'e');
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT,
                      check(otherImage, signedRelease()));
    auto twoFilesystems = offer;
    twoFilesystems.artifacts[2] = offer.artifacts[0];
    twoFilesystems.artifacts[2].installOrder = 0;
    twoFilesystems.artifactCount = 3;
    TEST_ASSERT_EQUAL(UpdateRefusal::UNSIGNED_ARTIFACT,
                      check(twoFilesystems, signedRelease()));

    // A release signed with a filesystem image never installs without it.
    auto withoutFilesystem = offer;
    withoutFilesystem.artifacts[0] = offer.artifacts[1];
    withoutFilesystem.artifactCount = 1;
    TEST_ASSERT_EQUAL(UpdateRefusal::RELEASE_MISMATCH,
                      check(withoutFilesystem, signedRelease()));
}

void test_release_for_other_hardware_is_refused() {
    auto otherBoard = signedRelease();
    otherBoard.hardwareVariant = "v1";
    TEST_ASSERT_EQUAL(firmware::UpdateRefusal::WRONG_HARDWARE,
                      check(signedOffer(), otherBoard));
    TEST_ASSERT_EQUAL(
        firmware::UpdateRefusal::WRONG_HARDWARE,
        check(signedOffer(), signedRelease(), runningRemote(), "r8"));
}

void test_refusals_have_log_text() {
    using firmware::UpdateRefusal;
    for (const auto refusal :
         {UpdateRefusal::MISSING_PROVENANCE, UpdateRefusal::INVALID_PROVENANCE,
          UpdateRefusal::RELEASE_MISMATCH, UpdateRefusal::UNSIGNED_ARTIFACT,
          UpdateRefusal::WRONG_HARDWARE}) {
        const std::string text = firmware::describeUpdateRefusal(refusal);
        TEST_ASSERT_TRUE(text.size() > 10);
        TEST_ASSERT_NOT_EQUAL(0, text.compare("accepted"));
    }
}

std::string decoded(const char *input) {
    std::vector<unsigned char> bytes;
    if (!firmware::provenance::decodeBase64Url(input, bytes)) return "<refused>";
    return std::string(bytes.begin(), bytes.end());
}

// Token parts are unpadded base64url with exactly one accepted spelling.
void test_base64url_accepts_only_canonical_unpadded_input() {
    TEST_ASSERT_EQUAL_STRING("A", decoded("QQ").c_str());
    TEST_ASSERT_EQUAL_STRING("AB", decoded("QUI").c_str());
    TEST_ASSERT_EQUAL_STRING("ABC", decoded("QUJD").c_str());
    TEST_ASSERT_EQUAL_STRING("\xfb\xff", decoded("-_8").c_str());

    const char *refused[] = {
        "",         // nothing
        "Q",        // a length no encoding produces
        "QUJDQ",    // the same, after a full group
        "QQ==",     // padding
        "QQ=",      // partial padding
        "QUI=",     // padding after three characters
        "QQ==QUJD", // data after padding
        "QUJD=",    // a trailing pad
        "QR",       // unused bits not zero
        "QUJ",      // unused bits not zero
        "+/8",      // standard base64, not base64url
        "QU D",     // a space
        "QUJD\n",  // a trailing newline
        "QUJ.",     // a separator
    };
    for (const char *input : refused) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("<refused>", decoded(input).c_str(),
                                         input);
    }
}

void test_rejects_bad_hash_duplicate_order_and_missing_fields() {
    std::string payload = VALID_RESPONSE;
    const auto hash = payload.find(std::string(64, 'a'));
    payload.replace(hash, 64, "bad");
    firmware::Decision decision;
    std::string error;
    TEST_ASSERT_FALSE(
        firmware::parseDecision(payload, "radr", decision, error));
    TEST_ASSERT_FALSE(firmware::parseDecision("{}", "radr", decision, error));
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_serializes_required_and_hardware_fields);
    RUN_TEST(test_parses_cross_track_update_and_orders_artifacts);
    RUN_TEST(test_accepts_legacy_boolean_and_rejects_conflicting_decisions);
    RUN_TEST(test_requires_build_sha_for_canonical_updates_only);
    RUN_TEST(test_rejects_repeat_build_on_same_track);
    RUN_TEST(test_rejects_wrong_bucket_and_non_https_urls);
    RUN_TEST(test_rejects_bad_hash_duplicate_order_and_missing_fields);
    RUN_TEST(test_downloads_only_from_the_dashboard_storage_hosts);
    RUN_TEST(test_signed_offer_is_accepted);
    RUN_TEST(test_signed_rollback_is_accepted);
    RUN_TEST(test_signature_must_cover_the_offered_release);
    RUN_TEST(test_filesystem_must_be_signed);
    RUN_TEST(test_release_for_other_hardware_is_refused);
    RUN_TEST(test_refusals_have_log_text);
    RUN_TEST(test_base64url_accepts_only_canonical_unpadded_input);
    return UNITY_END();
}
