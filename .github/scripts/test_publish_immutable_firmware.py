import argparse
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import publish_immutable_firmware as publisher


parse_artifact = publisher.parse_artifact
read_version = publisher.read_version


class PublisherTests(unittest.TestCase):
    def test_reads_numeric_semantic_version(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Version.h"
            path.write_text('#define VERSION "1.2.3"\n')
            self.assertEqual(read_version(path), "1.2.3")

    def test_rejects_missing_artifact(self):
        with self.assertRaises(argparse.ArgumentTypeError):
            parse_artifact("application:missing.bin:1:true")

    def test_parses_installable_artifact(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "firmware.bin"
            path.write_bytes(b"firmware")
            artifact = parse_artifact(f"application:{path}:2:true")
            self.assertTrue(artifact.installable)
            self.assertEqual(artifact.install_order, 2)
            self.assertEqual(artifact.sha256, "c3bf47ea1f4a4a605470313cacb3a44f4a461f68c6faeab07e737610cb5ac835")

    def test_parses_non_installable_web_installer(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "web-installer.bin"
            path.write_bytes(b"merged-factory-image")
            artifact = parse_artifact(f"web-installer:{path}:5:false")
            self.assertEqual(artifact.role, "web-installer")
            self.assertFalse(artifact.installable)

    def test_rejects_installable_web_installer(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "web-installer.bin"
            path.write_bytes(b"merged-factory-image")
            with self.assertRaisesRegex(
                argparse.ArgumentTypeError, "must be non-installable"
            ):
                parse_artifact(f"web-installer:{path}:5:true")

    def test_release_includes_web_installer_as_optional(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            version_file = root / "Version.h"
            version_file.write_text('#define VERSION "1.2.3"\n', encoding="utf-8")
            artifact_specs = (
                ("filesystem", "littlefs.bin", 1, True),
                ("application", "firmware.bin", 2, True),
                ("bootloader", "bootloader.bin", 3, False),
                ("partitions", "partitions.bin", 4, False),
                ("web-installer", "web-installer.bin", 5, False),
            )
            artifacts = []
            for role, filename, order, installable in artifact_specs:
                path = root / filename
                path.write_bytes(filename.encode())
                artifacts.append(publisher.Artifact(role, path, order, installable))
            args = argparse.Namespace(
                device_type="radr",
                track="staging",
                build_sha="abcdef0",
                version_file=version_file,
                kind="firmware",
                artifact=artifacts,
            )
            upload_payload = {}
            release_payload = {}

            signed_images = {}

            def create_provenance(_args, _version, _manifest, application, filesystem, path, order):
                signed_images["application"] = application.filename
                signed_images["filesystem"] = filesystem.filename
                path.write_text('{"provenance":"test.token.value"}\n')
                return publisher.Artifact("provenance", path, order, False), "test.token.value"

            requested_urls = []

            def request_json(url, _token, payload):
                requested_urls.append(url)
                if url.endswith("/uploads"):
                    upload_payload.update(payload)
                    return {
                        "objectPrefix": "releases/1.2.3/abcdef0",
                        "uploads": [
                            {
                                "filename": artifact["filename"],
                                "signedUrl": f"https://upload.invalid/{artifact['filename']}",
                                "publicUrl": f"https://public.invalid/{artifact['filename']}",
                                "objectPath": f"releases/1.2.3/abcdef0/{artifact['filename']}",
                            }
                            for artifact in payload["artifacts"]
                        ],
                    }
                if url.endswith("/releases"):
                    release_payload.update(payload)
                    return {"releaseId": "release-id"}
                return {}

            with (
                mock.patch.dict(
                    os.environ,
                    {
                        "FIRMWARE_PUBLISH_TOKEN": "test-token",
                        "RUNNER_TEMP": str(root / "runner-temp"),
                        "FIRMWARE_CONTROL_PLANE_BASE_URL": "https://control.invalid",
                        "FIRMWARE_UPLOAD_BASE_URL": "https://upload-host.invalid",
                    },
                    clear=True,
                ),
                mock.patch.object(publisher, "request_json", side_effect=request_json),
                mock.patch.object(publisher, "upload_file"),
                mock.patch.object(publisher, "verify_public_object"),
                mock.patch.object(
                    publisher, "create_provenance", side_effect=create_provenance
                ),
            ):
                self.assertEqual(publisher.publish(args), "release-id")

            self.assertIn(
                "web-installer",
                [artifact["role"] for artifact in upload_payload["artifacts"]],
            )
            self.assertEqual(upload_payload["kind"], "firmware")
            self.assertEqual(
                [artifact["role"] for artifact in release_payload["artifacts"]],
                [
                    "filesystem",
                    "application",
                    "web-installer",
                    "manifest",
                    "provenance",
                ],
            )
            self.assertEqual(
                [artifact["required"] for artifact in release_payload["artifacts"]],
                [True, True, False, False, False],
            )
            self.assertEqual(release_payload["provenance"], "test.token.value")
            self.assertEqual(
                signed_images,
                {"application": "firmware.bin", "filesystem": "littlefs.bin"},
            )
            # The token goes only to the fixed dashboard hosts, whatever the
            # job environment says.
            self.assertEqual(
                requested_urls,
                [
                    "https://staging.researchanddesire.com/api/internal/firmware/v1/uploads",
                    "https://dashboard.researchanddesire.com/api/internal/firmware/v1/releases",
                    "https://dashboard.researchanddesire.com/api/internal/firmware/v1/validations",
                    "https://dashboard.researchanddesire.com/api/internal/firmware/v1/validations",
                    "https://dashboard.researchanddesire.com/api/internal/firmware/v1/validations",
                ],
            )

    def test_publish_checks_web_installer_non_installable_invariant_first(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            version_file = root / "Version.h"
            version_file.write_text('#define VERSION "1.2.3"\n', encoding="utf-8")
            application = root / "firmware.bin"
            application.write_bytes(b"firmware")
            web_installer = root / "web-installer.bin"
            web_installer.write_bytes(b"merged")
            args = argparse.Namespace(
                device_type="radr",
                track="staging",
                build_sha="abcdef0",
                version_file=version_file,
                kind="firmware",
                artifact=[
                    publisher.Artifact("application", application, 1, True),
                    publisher.Artifact("web-installer", web_installer, 2, True),
                ],
            )
            with (
                mock.patch.dict(
                    os.environ, {"FIRMWARE_PUBLISH_TOKEN": "test-token"}, clear=True
                ),
                self.assertRaisesRegex(RuntimeError, "must be non-installable"),
            ):
                publisher.publish(args)

    def test_release_includes_manifest_and_provenance(self):
        application = publisher.Artifact(
            "application", Path("firmware.bin"), 2, True
        )
        manifest = publisher.Artifact("manifest", Path("manifest.json"), 5, False)
        provenance = publisher.Artifact(
            "provenance", Path("provenance.json"), 7, False
        )
        self.assertEqual(
            [
                artifact.role
                for artifact in publisher.complete_release_artifacts(
                    [application], manifest, provenance
                )
            ],
            ["application", "manifest", "provenance"],
        )

    def test_control_plane_hosts_are_fixed(self):
        with mock.patch.dict(
            os.environ,
            {
                "FIRMWARE_CONTROL_PLANE_BASE_URL": "https://control.invalid",
                "FIRMWARE_UPLOAD_BASE_URL": "https://upload-host.invalid",
            },
        ):
            self.assertEqual(
                publisher.control_plane_urls("main"),
                (
                    "https://dashboard.researchanddesire.com",
                    "https://dashboard.researchanddesire.com",
                ),
            )
            self.assertEqual(
                publisher.control_plane_urls("staging"),
                (
                    "https://dashboard.researchanddesire.com",
                    "https://staging.researchanddesire.com",
                ),
            )

    def test_publish_fails_when_the_control_plane_refuses_provenance(self):
        """A release is never published without its signed provenance."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            version_file = root / "Version.h"
            version_file.write_text('#define VERSION "1.2.3"\n', encoding="utf-8")
            artifacts = []
            for role, filename, order, installable in (
                ("filesystem", "littlefs.bin", 1, True),
                ("application", "firmware.bin", 2, True),
                ("web-installer", "web-installer.bin", 5, False),
            ):
                path = root / filename
                path.write_bytes(filename.encode())
                artifacts.append(publisher.Artifact(role, path, order, installable))
            requests = []

            def create_provenance(_args, _version, _manifest, _application, _filesystem, path, order):
                path.write_text('{"provenance":"test.token.value"}\n')
                return publisher.Artifact("provenance", path, order, False), "test.token.value"

            def request_json(url, _token, payload):
                requests.append((url, payload))
                raise publisher.ControlPlaneHttpError(
                    400,
                    '{"issues":[{"code":"invalid_value","values":'
                    '["application","manifest","release"],"path":'
                    '["artifacts",6,"role"]}]}',
                )

            args = argparse.Namespace(
                device_type="radr",
                track="main",
                build_sha="abcdef1",
                version_file=version_file,
                kind="firmware",
                artifact=artifacts,
            )
            with (
                mock.patch.dict(
                    os.environ,
                    {
                        "FIRMWARE_PUBLISH_TOKEN": "test-token",
                        "RUNNER_TEMP": str(root / "runner"),
                    },
                    clear=True,
                ),
                mock.patch.object(publisher, "request_json", side_effect=request_json),
                mock.patch.object(publisher, "upload_file") as upload_file,
                mock.patch.object(
                    publisher, "create_provenance", side_effect=create_provenance
                ),
            ):
                with self.assertRaises(publisher.ControlPlaneHttpError):
                    publisher.publish(args)

            self.assertEqual(len(requests), 1)
            url, payload = requests[0]
            self.assertEqual(
                url,
                "https://dashboard.researchanddesire.com/api/internal/firmware/v1/uploads",
            )
            self.assertIn("provenance", {item["role"] for item in payload["artifacts"]})
            self.assertFalse(hasattr(publisher, "requires_legacy_production_envelope"))
            upload_file.assert_not_called()

    def test_provenance_signs_the_filesystem_image(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = bytearray(64)
            image[0] = 0xE9
            application_path = root / "firmware.bin"
            application_path.write_bytes(bytes(image))
            filesystem_path = root / "littlefs.bin"
            filesystem_path.write_bytes(b"littlefs-image" * 7)
            manifest_path = root / "manifest.json"
            manifest_path.write_bytes(b"{}\n")
            application = publisher.Artifact("application", application_path, 2, True)
            filesystem = publisher.Artifact("filesystem", filesystem_path, 1, True)
            manifest = publisher.Artifact("manifest", manifest_path, 6, False)
            args = argparse.Namespace(
                device_type="radr", track="staging", build_sha="abcdef0", kind="firmware"
            )

            claims = publisher.provenance_claims(
                args, "1.2.3", manifest, application, filesystem
            )
            self.assertEqual(claims["filesystemSha256"], filesystem.sha256)
            self.assertEqual(claims["filesystemSizeBytes"], 98)
            self.assertEqual(claims["applicationSha256"], application.sha256)
            self.assertEqual(claims["applicationSizeBytes"], 64)
            self.assertEqual(claims["hardwareVariant"], "default")

            without = publisher.provenance_claims(
                args, "1.2.3", manifest, application, None
            )
            self.assertNotIn("filesystemSha256", without)
            self.assertNotIn("filesystemSizeBytes", without)

    def test_publish_refuses_images_remotes_would_not_install(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            version_file = root / "Version.h"
            version_file.write_text('#define VERSION "1.2.3"\n', encoding="utf-8")

            def artifact(role, filename, order, installable):
                path = root / filename
                path.write_bytes(filename.encode())
                return publisher.Artifact(role, path, order, installable)

            web_installer = artifact("web-installer", "web-installer.bin", 9, False)
            application = artifact("application", "firmware.bin", 2, True)
            cases = {
                "at most one installable filesystem": [
                    artifact("filesystem", "littlefs.bin", 1, True),
                    artifact("filesystem", "littlefs-2.bin", 3, True),
                    application,
                ],
                "only application and filesystem": [
                    artifact("bootloader", "bootloader.bin", 1, True),
                    application,
                ],
                "exactly one installable application": [
                    application,
                    artifact("application", "firmware-2.bin", 3, True),
                ],
            }
            for message, artifacts in cases.items():
                args = argparse.Namespace(
                    device_type="radr",
                    track="staging",
                    build_sha="abcdef0",
                    version_file=version_file,
                    kind="firmware",
                    artifact=[*artifacts, web_installer],
                )
                with (
                    self.subTest(message),
                    mock.patch.dict(
                        os.environ, {"FIRMWARE_PUBLISH_TOKEN": "test-token"}, clear=True
                    ),
                    mock.patch.object(publisher, "request_json") as request_json,
                    self.assertRaisesRegex(RuntimeError, message),
                ):
                    publisher.publish(args)
                request_json.assert_not_called()

if __name__ == "__main__":
    unittest.main()
