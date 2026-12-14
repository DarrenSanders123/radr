import argparse
import hashlib
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import download_verified_release as downloader
import publish_immutable_firmware as publisher


FIXTURE = json.loads(
    (Path(__file__).with_name("firmware_provenance_test_vector.json")).read_text()
)

# The vector is signed by a throwaway key, never a release key. Tests trust it
# for the staging track explicitly; the real trust map never does.
TRUST_VECTOR_KEY = mock.patch.dict(
    downloader.PROVENANCE_KEYS,
    {FIXTURE["keyId"]: ("staging", FIXTURE["publicKeyPem"])},
)


def generate_throwaway_key(directory: Path) -> tuple[str, str, str]:
    """Return a new P-256 key made for one test: private PEM, public PEM and
    the public key's DER fingerprint. It lives only in the test's temporary
    directory."""
    key_path = directory / "throwaway.pem"
    subprocess.run(
        ["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt",
         "ec_paramgen_curve:P-256", "-out", str(key_path)],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    public_pem = subprocess.run(
        ["openssl", "pkey", "-in", str(key_path), "-pubout"],
        check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
    ).stdout.decode()
    public_der = subprocess.run(
        ["openssl", "pkey", "-in", str(key_path), "-pubout", "-outform", "DER"],
        check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
    ).stdout
    return key_path.read_text(), public_pem, hashlib.sha256(public_der).hexdigest()


class FirmwareProvenanceTests(unittest.TestCase):
    @TRUST_VECTOR_KEY
    def test_shared_vector_verifies(self):
        claims = downloader.verify_provenance(FIXTURE["compactJws"], "staging")
        self.assertEqual(claims, FIXTURE["claims"])

    @TRUST_VECTOR_KEY
    def test_staging_vector_is_not_valid_for_production(self):
        with self.assertRaisesRegex(RuntimeError, "does not match the track"):
            downloader.verify_provenance(FIXTURE["compactJws"], "main")

    def test_vector_is_not_signed_by_a_release_key(self):
        self.assertNotIn(FIXTURE["keyId"], downloader.PROVENANCE_KEYS)
        self.assertNotIn(
            FIXTURE["publicKeyFingerprintSha256"],
            {fingerprint for _, fingerprint in publisher.PROVENANCE_KEYS.values()},
        )
        firmware_verifier = (
            Path(__file__).resolve().parents[2]
            / "software/firmware/lib/FirmwareUpdateProtocol/src/FirmwareProvenance.h"
        ).read_text()
        self.assertNotIn(FIXTURE["keyId"], firmware_verifier)
        self.assertNotIn(
            FIXTURE["publicKeyPem"].splitlines()[1], firmware_verifier
        )
        for track in ("staging", "main"):
            with self.assertRaisesRegex(RuntimeError, "does not match the track"):
                downloader.verify_provenance(FIXTURE["compactJws"], track)

    def test_signed_provenance_covers_the_filesystem_image(self):
        """The publisher's real signer, with a key made for this test only."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private_pem, public_pem, fingerprint = generate_throwaway_key(root)
            image = bytearray(64)
            image[0] = 0xE9
            application_path = root / "firmware.bin"
            application_path.write_bytes(bytes(image))
            filesystem_path = root / "littlefs.bin"
            filesystem_path.write_bytes(b"littlefs" * 100)
            manifest_path = root / "manifest.json"
            manifest_path.write_text("{}\n", encoding="utf-8")
            args = argparse.Namespace(
                track="staging", device_type="radr", kind="firmware",
                build_sha="abcdef1",
            )
            application = publisher.Artifact("application", application_path, 2, True)
            filesystem = publisher.Artifact("filesystem", filesystem_path, 1, True)
            manifest = publisher.Artifact("manifest", manifest_path, 6, False)
            with (
                mock.patch.dict(
                    os.environ,
                    {"FIRMWARE_PROVENANCE_SIGNING_KEY_PEM": private_pem,
                     "PATH": os.environ.get("PATH", "")},
                    clear=True,
                ),
                mock.patch.dict(
                    publisher.PROVENANCE_KEYS,
                    {"staging": ("rd-fw-throwaway-test", fingerprint)},
                ),
                mock.patch.dict(
                    downloader.PROVENANCE_KEYS,
                    {"rd-fw-throwaway-test": ("staging", public_pem)},
                ),
            ):
                artifact, token = publisher.create_provenance(
                    args, "1.2.3", manifest, application, filesystem,
                    root / "provenance.json", 7,
                )
                claims = downloader.verify_provenance(token, "staging")
            self.assertEqual(artifact.role, "provenance")
            self.assertEqual(claims["filesystemSha256"], filesystem.sha256)
            self.assertEqual(claims["filesystemSizeBytes"], 800)
            self.assertEqual(claims["applicationSha256"], application.sha256)
            self.assertEqual(claims["deviceType"], "radr")
            self.assertEqual(claims["hardwareVariant"], "default")
            self.assertEqual(
                json.loads(artifact.path.read_text()), {"provenance": token}
            )

    def test_release_download_sends_the_token_only_to_the_dashboard(self):
        urls = []

        def fetch(url, token=None):
            urls.append((url, token))
            raise RuntimeError("stop after the first request")

        with (
            mock.patch.dict(
                os.environ,
                {"FIRMWARE_PUBLISH_TOKEN": "test-token",
                 "FIRMWARE_CONTROL_PLANE_BASE_URL": "https://control.invalid"},
                clear=True,
            ),
            mock.patch.object(downloader, "fetch", side_effect=fetch),
            self.assertRaisesRegex(RuntimeError, "stop after"),
        ):
            downloader.download_release("release-id", "main", "radr", Path("unused"))
        self.assertEqual(
            urls,
            [(
                "https://dashboard.researchanddesire.com/api/internal/firmware/v1/"
                "releases/release-id?track=main",
                "test-token",
            )],
        )

    @TRUST_VECTOR_KEY
    def test_malformed_and_truncated_signatures_fail(self):
        with self.assertRaises(RuntimeError):
            downloader.verify_provenance("!" + FIXTURE["compactJws"], "staging")
        with self.assertRaises(RuntimeError):
            downloader.verify_provenance(FIXTURE["compactJws"][:-20], "staging")

    def test_signing_secret_is_required(self):
        with mock.patch.dict(os.environ, {}, clear=True):
            with self.assertRaisesRegex(RuntimeError, "is required"):
                publisher.sign_provenance("staging", FIXTURE["claims"])

    def test_wrong_signing_key_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            key_path = Path(directory) / "wrong.pem"
            subprocess.run(
                [
                    "openssl",
                    "genpkey",
                    "-algorithm",
                    "EC",
                    "-pkeyopt",
                    "ec_paramgen_curve:P-256",
                    "-out",
                    str(key_path),
                ],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            with mock.patch.dict(
                os.environ,
                {"FIRMWARE_PROVENANCE_SIGNING_KEY_PEM": key_path.read_text(), "PATH": os.environ.get("PATH", "")},
                clear=True,
            ):
                with self.assertRaisesRegex(RuntimeError, "does not match"):
                    publisher.sign_provenance("staging", FIXTURE["claims"])

    def test_runtime_hash_uses_validated_appended_digest(self):
        image = bytearray(64)
        image[0] = 0xE9
        image[23] = 1
        image.extend(hashlib.sha256(image).digest())
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "firmware.bin"
            path.write_bytes(image)
            artifact = publisher.Artifact("application", path, 0, True)
            self.assertEqual(
                publisher.runtime_image_sha256(artifact),
                image[-32:].hex(),
            )
            image[-1] ^= 1
            path.write_bytes(image)
            with self.assertRaisesRegex(RuntimeError, "invalid appended"):
                publisher.runtime_image_sha256(artifact)

    def test_hardware_root_of_trust_features_remain_disabled(self):
        repository = Path(__file__).resolve().parents[2]
        configuration_paths = list(repository.rglob("platformio.ini"))
        configuration_paths.extend(repository.rglob("sdkconfig*"))
        configuration_paths = [
            path
            for path in configuration_paths
            if ".pio" not in path.parts and path.is_file()
        ]
        combined = "\n".join(
            path.read_text(errors="replace") for path in configuration_paths
        )
        forbidden = (
            "CONFIG_SECURE_BOOT=y",
            "CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT=y",
            "CONFIG_FLASH_ENCRYPTION_ENABLED=y",
        )
        for setting in forbidden:
            self.assertNotIn(setting, combined)


if __name__ == "__main__":
    unittest.main()
