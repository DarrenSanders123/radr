"""Signed Wi-Fi updates through the RADR's own verifier and installer, on the host.

The firmware's FirmwareProvenance.h, FirmwareUpdateProtocol.h and
FirmwareUpdateRuntime.h are compiled unchanged with fixture.cpp, except that
the staging release key slot trusts a P-256 key made for this run only. Tokens
are signed by the publisher's own signer (`.github/scripts`) with that key, so
the claims the publisher writes are the claims the remote checks. No release
key, network or device is used; every key lives in a temporary directory.

Needs a C++17 compiler with sanitizers, OpenSSL (command line and libcrypto)
and the native test dependencies: run `pio test -e test_native` first.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from dataclasses import dataclass
from pathlib import Path
from unittest import mock

FIRMWARE = Path(__file__).resolve().parents[2]
REPOSITORY = FIRMWARE.parents[1]
HERE = Path(__file__).resolve().parent
LIBRARY = FIRMWARE / "lib/FirmwareUpdateProtocol/src"
ARDUINO_JSON = FIRMWARE / ".pio/libdeps/test_native/ArduinoJson/src"
sys.path.insert(0, str(REPOSITORY / ".github/scripts"))

import publish_immutable_firmware as publisher  # noqa: E402

TEST_KEY_ID = "rd-fw-test-throwaway"
STORAGE = "https://meuaxbjzqrszxdvmacug.supabase.co/storage/v1/object/public/radr-firmware/releases/1.0.43"
BUILD_SHA = "0123456789abcdef0123456789abcdef01234567"


@dataclass(frozen=True)
class Key:
    private_pem: str
    public_pem: str
    fingerprint: str


def make_key(directory: Path, name: str) -> Key:
    path = directory / f"{name}.pem"
    subprocess.run(
        ["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt",
         "ec_paramgen_curve:P-256", "-out", str(path)],
        check=True, capture_output=True,
    )
    public_pem = subprocess.run(
        ["openssl", "pkey", "-in", str(path), "-pubout"],
        check=True, capture_output=True, text=True,
    ).stdout
    public_der = subprocess.run(
        ["openssl", "pkey", "-in", str(path), "-pubout", "-outform", "DER"],
        check=True, capture_output=True,
    ).stdout
    return Key(path.read_text(), public_pem, hashlib.sha256(public_der).hexdigest())


def sign(claims: dict, key: Key, kid: str = TEST_KEY_ID) -> str:
    """Sign with the publisher's own signer, as the release job does."""
    with (
        mock.patch.dict(
            os.environ,
            {"FIRMWARE_PROVENANCE_SIGNING_KEY_PEM": key.private_pem,
             "PATH": os.environ.get("PATH", "")},
            clear=True,
        ),
        mock.patch.dict(
            publisher.PROVENANCE_KEYS, {claims["track"]: (kid, key.fingerprint)}
        ),
    ):
        return publisher.sign_provenance(claims["track"], claims)


def verifier_trusting(key: Key) -> str:
    """The firmware verifier with its staging key slot holding `key`."""
    source = (LIBRARY / "FirmwareProvenance.h").read_text()
    pem = re.search(
        r'(STAGING_PUBLIC_KEY = R"KEY\()(-----BEGIN PUBLIC KEY-----\n.*?'
        r'-----END PUBLIC KEY-----\n)(\)KEY")',
        source, re.S,
    )
    kid = re.search(r'(STAGING_KEY_ID = ")([^"]+)(")', source)
    assert pem is not None and kid is not None
    assert TEST_KEY_ID not in source and key.public_pem not in source
    source = source.replace(pem.group(0), pem.group(1) + key.public_pem + pem.group(3), 1)
    return source.replace(kid.group(0), kid.group(1) + TEST_KEY_ID + kid.group(3), 1)


class SignedUpdateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if shutil.which("openssl") is None:
            raise AssertionError("openssl is required")
        if not (ARDUINO_JSON / "ArduinoJson.h").is_file():
            raise AssertionError("run `pio test -e test_native` first (ArduinoJson)")
        cls.temporary = tempfile.TemporaryDirectory(prefix="radr-signed-update-")
        cls.directory = Path(cls.temporary.name)
        cls.trusted = make_key(cls.directory, "trusted")
        cls.untrusted = make_key(cls.directory, "untrusted")

        build = cls.directory / "build"
        build.mkdir()
        for name in ("FirmwareUpdateProtocol.h", "FirmwareUpdateRuntime.h"):
            shutil.copyfile(LIBRARY / name, build / name)
        (build / "FirmwareProvenance.h").write_text(verifier_trusting(cls.trusted))
        compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
        if compiler is None:
            raise AssertionError("a C++17 compiler is required")
        try:
            crypto = shlex.split(subprocess.check_output(
                ["pkg-config", "--cflags", "--libs", "libcrypto"], text=True))
        except (OSError, subprocess.CalledProcessError):
            crypto = ["-lcrypto"]
        cls.binary = cls.directory / "fixture"
        command = [
            compiler, "-std=c++17", "-g", "-O1", "-Wall", "-Wextra", "-Werror",
            # ArduinoJson 7 trips a GCC false positive once inlined.
            "-Wno-maybe-uninitialized",
            "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
            "-DARDUINO_ARCH_ESP32",
            "-I", str(build), "-I", str(HERE / "mocks"), "-isystem", str(ARDUINO_JSON),
            str(HERE / "fixture.cpp"), "-o", str(cls.binary), *crypto,
        ]
        compiled = subprocess.run(command, capture_output=True, text=True)
        if compiled.returncode != 0:
            raise AssertionError(compiled.stdout + compiled.stderr)

        images = cls.directory / "images"
        images.mkdir()
        application = bytearray(os.urandom(4096))
        application[0] = 0xE9  # an ESP app image without an appended digest
        application[23] = 0
        cls.application = cls.image(images, "application", "firmware.bin", 2, bytes(application))
        cls.filesystem = cls.image(images, "filesystem", "littlefs.bin", 1, os.urandom(8192))
        other_application = bytearray(application)
        other_application[100] ^= 0xFF
        cls.other_application = cls.image(
            images, "application", "other.bin", 2, bytes(other_application))
        cls.other_filesystem = cls.image(images, "filesystem", "other-fs.bin", 1, os.urandom(8192))
        cls.manifest = cls.image(images, "manifest", "manifest.json", 6, b"{}\n")

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    @staticmethod
    def image(directory, role, name, order, content):
        path = directory / name
        path.write_bytes(content)
        return publisher.Artifact(role, path, order, role in {"application", "filesystem"})

    def claims(self, *, application=None, filesystem="signed", track="staging",
               device_type="radr", version="1.0.43", hardware_variant="default",
               kind="firmware"):
        args = argparse.Namespace(
            track=track, device_type=device_type, kind=kind, build_sha=BUILD_SHA,
            hardware_variant=hardware_variant,
        )
        return publisher.provenance_claims(
            args, version, self.manifest, application or self.application,
            self.filesystem if filesystem == "signed" else filesystem,
        )

    def offer(self, name, token, **changes):
        artifacts = [
            {"role": item.role, "url": f"{STORAGE}/{item.filename}", "sha256": item.sha256,
             "sizeBytes": item.size_bytes, "installOrder": item.install_order}
            for item in (self.filesystem, self.application)
        ]
        case = {
            "name": name, "token": token, "nextHopVersion": "1.0.43",
            "buildSha": BUILD_SHA, "artifacts": artifacts,
        }
        case.update(changes)
        return case

    def run_cases(self, cases):
        path = self.directory / "cases.json"
        path.write_text(json.dumps(cases))
        environment = dict(os.environ, ASAN_OPTIONS="halt_on_error=1",
                           UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
        finished = subprocess.run(
            [str(self.binary), "stage", str(path)], capture_output=True, text=True,
            env=environment, timeout=120,
        )
        self.assertEqual(finished.returncode, 0, finished.stderr)
        results = [json.loads(line) for line in finished.stdout.splitlines()]
        self.assertEqual([item["name"] for item in results], [item["name"] for item in cases])
        return {item["name"]: item for item in results}

    def assert_refused(self, results, name, refusal):
        result = results[name]
        self.assertEqual(result["refusal"], refusal, name)
        # A refusal stores nothing and leaves nothing to install against.
        self.assertEqual(result["stored"], 0, name)
        self.assertEqual(result["applicationSha256"], "", name)
        self.assertEqual(result["filesystemSha256"], "", name)

    def test_signed_offers(self):
        token = sign(self.claims(), self.trusted)
        header, payload, signature = token.split(".")
        application_only = sign(self.claims(filesystem=None), self.trusted)
        # A signature part that uses '-' or '_', so the '+'/'/' spelling of the
        # same bytes can be offered.
        url_safe = token
        for _ in range(64):
            if re.search(r"[-_]", url_safe.rsplit(".", 1)[1]):
                break
            url_safe = sign(self.claims(), self.trusted)
        url_signature = url_safe.rsplit(".", 1)[1]
        self.assertRegex(url_signature, r"[-_]")
        # 64 signature bytes leave 4 unused bits in the last character; set one.
        alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"
        noncanonical = alphabet[alphabet.index(signature[-1]) | 1]
        self.assertEqual(len(signature), 86)
        vector = json.loads(
            (REPOSITORY / ".github/scripts/firmware_provenance_test_vector.json").read_text())
        without_filesystem = [item for item in self.offer("x", token)["artifacts"]
                              if item["role"] == "application"]

        def offer_with(role, **fields):
            artifacts = self.offer("x", token)["artifacts"]
            for item in artifacts:
                if item["role"] == role:
                    item.update(fields)
            return artifacts

        cases = [
            self.offer("signed", token),
            self.offer("signed rollback", token, currentVersion="1.0.50"),
            self.offer("signed from the other track", token, reportedTrack="main",
                       currentVersion="1.0.50"),
            self.offer("no update", "", shouldUpdate=False, artifacts=[], nextHopVersion=""),
            self.offer("application only", application_only, artifacts=without_filesystem),
            # No provenance, or provenance that does not verify.
            self.offer("no provenance", ""),
            self.offer("unknown key", sign(self.claims(), self.untrusted)),
            self.offer("test vector key", vector["compactJws"]),
            self.offer("not a token", "not.a.token"),
            self.offer("staging key for main", sign(self.claims(track="main"), self.trusted),
                       assignedTrack="main"),
            self.offer("other assigned track", token, assignedTrack="main"),
            self.offer("other device", token, deviceType="ossm"),
            self.offer("token for another device",
                       sign(self.claims(device_type="ossm"), self.trusted)),
            self.offer("other version", token, nextHopVersion="1.0.44"),
            self.offer("other build", token, buildSha="fedcba9876543210"),
            # Genuine provenance that does not cover the offer.
            self.offer("other kind", token, kind="migration"),
            self.offer("other application image", token,
                       artifacts=offer_with("application", sha256="a" * 64)),
            self.offer("other application size", token,
                       artifacts=offer_with("application",
                                            sizeBytes=self.application.size_bytes + 1)),
            self.offer("token for another application",
                       sign(self.claims(application=self.other_application), self.trusted)),
            self.offer("filesystem left out", token, artifacts=without_filesystem),
            self.offer("filesystem not signed", application_only),
            self.offer("other filesystem image", token,
                       artifacts=offer_with("filesystem", sha256=self.other_filesystem.sha256)),
            self.offer("other filesystem size", token,
                       artifacts=offer_with("filesystem",
                                            sizeBytes=self.filesystem.size_bytes - 1)),
            self.offer("token for another filesystem",
                       sign(self.claims(filesystem=self.other_filesystem), self.trusted)),
            self.offer("other hardware", sign(self.claims(hardware_variant="v1"), self.trusted)),
            self.offer("built for other hardware", token, hardwareVariant="r8"),
            # Only the one canonical spelling of a token is accepted.
            self.offer("padded signature", token + "="),
            self.offer("double padded signature", token + "=="),
            self.offer("data after padding", token + "=AAAA"),
            self.offer("noncanonical signature bits", token[:-1] + noncanonical),
            self.offer("standard base64 alphabet",
                       url_safe.rsplit(".", 1)[0] + "."
                       + url_signature.replace("-", "+").replace("_", "/")),
            self.offer("padded payload", f"{header}.{payload}=.{signature}"),
            self.offer("trailing newline", token + "\n"),
            self.offer("extra part", token + ".AAAA"),
        ]
        results = self.run_cases(cases)

        accepted = results["signed"]
        self.assertEqual(accepted["refusal"], "NONE")
        self.assertTrue(accepted["pending"])
        self.assertEqual(accepted["stored"], 1)
        self.assertEqual(accepted["track"], "staging")
        self.assertEqual(accepted["deviceType"], "radr")
        self.assertEqual(accepted["hardwareVariant"], "default")
        self.assertEqual(accepted["version"], "1.0.43")
        self.assertEqual(accepted["applicationSha256"], self.application.sha256)
        self.assertEqual(accepted["applicationSizeBytes"], self.application.size_bytes)
        self.assertEqual(accepted["filesystemSha256"], self.filesystem.sha256)
        self.assertEqual(accepted["filesystemSizeBytes"], self.filesystem.size_bytes)
        for name in ("signed rollback", "signed from the other track"):
            self.assertEqual(results[name]["refusal"], "NONE", name)
            self.assertTrue(results[name]["pending"], name)
        self.assertEqual(results["no update"]["refusal"], "NONE")
        self.assertEqual(results["no update"]["stored"], 0)
        self.assertEqual(results["no update"]["applicationSha256"], "")
        only = results["application only"]
        self.assertEqual(only["refusal"], "NONE")
        self.assertTrue(only["pending"])
        self.assertEqual(only["filesystemSha256"], "")
        self.assertEqual(only["filesystemSizeBytes"], 0)

        self.assert_refused(results, "no provenance", "MISSING_PROVENANCE")
        for name in (
            "unknown key", "test vector key", "not a token", "staging key for main",
            "other assigned track", "other device", "token for another device",
            "other version", "other build", "padded signature",
            "double padded signature", "data after padding",
            "noncanonical signature bits", "standard base64 alphabet",
            "padded payload", "trailing newline", "extra part",
        ):
            self.assert_refused(results, name, "INVALID_PROVENANCE")
        for name in (
            "other kind", "other application image", "other application size",
            "token for another application", "filesystem left out",
        ):
            self.assert_refused(results, name, "RELEASE_MISMATCH")
        for name in (
            "filesystem not signed", "other filesystem image", "other filesystem size",
            "token for another filesystem",
        ):
            self.assert_refused(results, name, "UNSIGNED_ARTIFACT")
        for name in ("other hardware", "built for other hardware"):
            self.assert_refused(results, name, "WRONG_HARDWARE")
        print(f"signed update cases: {len(results)}")

    def test_installer_checks_the_signed_image(self):
        finished = subprocess.run(
            [str(self.binary), "install"], capture_output=True, text=True, timeout=120,
            env=dict(os.environ, ASAN_OPTIONS="halt_on_error=1",
                     UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1"),
        )
        self.assertEqual(finished.returncode, 0, finished.stdout + finished.stderr)
        self.assertIn("installer checks passed", finished.stdout)
        print(finished.stdout.strip())


if __name__ == "__main__":
    unittest.main()
