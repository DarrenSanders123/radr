#!/usr/bin/env python3
"""Compare the dependency pins in platformio.ini with the latest upstream releases.

Run every week by dependency-pins.yml, and by hand with
`python .github/scripts/check_dependency_pins.py`.

- A registry package (`owner/name@1.2.3`, or a registry platform such as
  `native@1.2.1`) is compared with the versions the PlatformIO registry lists.
- The platform release zip (`https://github.com/<owner>/<repo>/releases/download/<tag>/...`)
  is compared with the release tags of that repository.
- A git package pinned by commit (`https://github.com/<owner>/<repo>.git#<sha>`)
  is current when the newest release tag of its repository is an ancestor of
  the pinned commit.

Only plain release versions count (digits and dots, with an optional `-N`
rebuild suffix); release candidates, betas and other tags are ignored, and for
the platform only tags named like its pin (as many numbers, the same width of
the first). Packages also named in `lib_ignore` are not built; they are listed
but never fail the check. A pin is
behind when a newer release exists in its own line: the same major version, or
for the platform the same first two numbers, which name its ESP-IDF and Arduino
core line. A newer line is reported in the summary but does not fail the
check, because moving to it is planned work rather than a fix.

The Markdown table goes to the file named by GITHUB_STEP_SUMMARY when it is
set. Exit status: 0 when every pin is current, 1 when a pin is behind or not an
exact pin, 2 when an upstream could not be read.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parents[2]
PLATFORMIO_INI = ROOT / "software" / "firmware" / "platformio.ini"
REGISTRY = "https://api.registry.platformio.org/v3/packages"
ESP_IDF_ADVISORIES = (
    "https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/security/vulnerabilities.html"
)

RELEASE = re.compile(r"^v?(\d+(?:\.\d+)*)(?:-(\d+))?$")
GITHUB_RELEASE_ZIP = re.compile(
    r"^https://github\.com/([\w.-]+)/([\w.-]+)/releases/download/([^/]+)/[^/]+$"
)
GIT_URL = re.compile(r"^(https://github\.com/[\w.-]+/[\w.-]+?)(?:\.git)?(?:#(.*))?$")
COMMIT = re.compile(r"^[0-9a-f]{40}$")
REGISTRY_SPEC = re.compile(r"^(?:([\w.-]+)/)?([^@/]+?)\s*@\s*(.+)$")


@dataclass(frozen=True)
class Pin:
    kind: str  # registry, release-zip, git-commit or unpinned
    name: str
    pinned: str
    source: str = ""  # registry type, or the repository URL
    owner: str = ""


@dataclass
class Result:
    pin: Pin
    status: str  # current, behind, newer-line, not-exact, no-release, lookup-failed, ignored
    latest_in_line: str = ""
    newest: str = ""
    note: str = ""


def release_key(name: str) -> tuple[int, ...] | None:
    """Sort key of a plain release version, or None for anything else."""
    match = RELEASE.match(name.strip())
    if not match:
        return None
    numbers = [int(part) for part in match.group(1).split(".")]
    numbers += [0] * (4 - len(numbers))
    return tuple(numbers) + (int(match.group(2) or 0),)


def line_of(name: str, depth: int) -> tuple[int, ...]:
    key = release_key(name)
    assert key is not None
    return key[:depth]


def ini_values(text: str) -> list[tuple[str, str, str]]:
    """(section, key, value) for every platform, lib_deps and lib_ignore entry."""
    found: list[tuple[str, str, str]] = []
    section, key = "", ""
    for raw in text.splitlines():
        line = raw.split(" ;", 1)[0].rstrip()
        stripped = line.strip()
        if not stripped or stripped.startswith((";", "#")):
            continue
        if stripped.startswith("[") and stripped.endswith("]"):
            section, key = stripped[1:-1], ""
            continue
        if not raw[0].isspace():
            name, _, value = stripped.partition("=")
            key = name.strip()
            value = value.strip()
            if key in ("platform", "lib_deps", "lib_ignore") and value:
                found.append((section, key, value))
            continue
        if key in ("lib_deps", "lib_ignore"):
            found.append((section, key, stripped))
    return found


def classify(key: str, value: str) -> Pin | None:
    if value.startswith("${"):
        return None
    match = GITHUB_RELEASE_ZIP.match(value)
    if match:
        owner, repo, tag = match.groups()
        return Pin("release-zip", f"{owner}/{repo}", tag, f"https://github.com/{owner}/{repo}")
    match = GIT_URL.match(value)
    if match:
        url, ref = match.groups()
        name = url.removeprefix("https://github.com/")
        if ref and COMMIT.match(ref):
            return Pin("git-commit", name, ref, url)
        return Pin("unpinned", name, ref or "(default branch)", url)
    match = REGISTRY_SPEC.match(value)
    package_type = "platform" if key == "platform" else "library"
    if match:
        owner, name, version = match.groups()
        owner = owner or ("platformio" if package_type == "platform" else "")
        if owner and release_key(version) is not None:
            return Pin("registry", f"{owner}/{name}", version, package_type, owner)
        return Pin("unpinned", f"{owner}/{name}" if owner else name, version, package_type, owner)
    return Pin("unpinned", value, "(no version)", package_type)


def parse_pins(text: str) -> list[Pin]:
    pins: list[Pin] = []
    for _, key, value in ini_values(text):
        if key == "lib_ignore":
            continue
        pin = classify(key, value)
        if pin and pin not in pins:
            pins.append(pin)
    return pins


def ignored_libraries(text: str) -> set[str]:
    return {value for _, key, value in ini_values(text) if key == "lib_ignore"}


def same_scheme(name: str, pinned: str) -> bool:
    """Whether a tag is named like the pin: as many numbers, same first width."""
    tag, pin = (RELEASE.match(value).group(1).split(".") for value in (name, pinned))
    return len(tag) == len(pin) and len(tag[0]) == len(pin[0])


def registry_versions(pin: Pin) -> list[str]:
    name = pin.name.split("/", 1)[1]
    url = f"{REGISTRY}/{pin.owner}/{pin.source}/{urllib.parse.quote(name)}"
    request = urllib.request.Request(url, headers={"Accept": "application/json"})
    with urllib.request.urlopen(request, timeout=30) as response:
        package = json.load(response)
    return [version["name"] for version in package.get("versions", [])]


def git(*args: str, cwd: str | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, timeout=120)


def release_tags(url: str) -> list[str]:
    listing = git("ls-remote", "--tags", "--refs", url)
    if listing.returncode != 0:
        raise RuntimeError(f"git ls-remote failed for {url}")
    return [line.split("refs/tags/", 1)[1] for line in listing.stdout.splitlines() if "refs/tags/" in line]


def commit_contains(url: str, commit: str, tag: str) -> bool:
    """Whether the release tag is an ancestor of (or is) the pinned commit."""
    with tempfile.TemporaryDirectory() as directory:
        if git("init", "--quiet", "--bare", directory).returncode != 0:
            raise RuntimeError("git init failed")
        fetched = git(
            "fetch", "--quiet", "--no-tags", "--filter=tree:0", url, commit,
            f"+refs/tags/{tag}:refs/tags/{tag}", cwd=directory,
        )
        if fetched.returncode != 0:
            raise RuntimeError(f"git fetch failed for {url}")
        ancestor = git("merge-base", "--is-ancestor", f"refs/tags/{tag}^{{commit}}", commit, cwd=directory)
        if ancestor.returncode not in (0, 1):
            raise RuntimeError(f"git merge-base failed for {url}")
        return ancestor.returncode == 0


@dataclass
class Upstream:
    registry_versions: Callable[[Pin], list[str]] = registry_versions
    release_tags: Callable[[str], list[str]] = release_tags
    commit_contains: Callable[[str, str, str], bool] = commit_contains


def compare_version(pin: Pin, versions: list[str], depth: int) -> Result:
    releases = sorted({v for v in versions if release_key(v) is not None}, key=release_key)
    if not releases:
        return Result(pin, "no-release", note="no upstream release")
    newest = releases[-1]
    line = line_of(pin.pinned, depth)
    in_line = [v for v in releases if line_of(v, depth) == line]
    latest_in_line = in_line[-1] if in_line else pin.pinned
    if release_key(latest_in_line) > release_key(pin.pinned):
        return Result(pin, "behind", latest_in_line, newest)
    if release_key(newest) > release_key(pin.pinned):
        return Result(pin, "newer-line", latest_in_line, newest, f"newer line {newest}")
    return Result(pin, "current", latest_in_line, newest)


def check(pin: Pin, upstream: Upstream, ignored: set[str] = frozenset()) -> Result:
    if pin.name.split("/")[-1] in ignored:
        return Result(pin, "ignored", note="in lib_ignore, not built")
    if pin.kind == "unpinned":
        return Result(pin, "not-exact", note="pin an exact version or commit")
    try:
        if pin.kind == "registry":
            return compare_version(pin, upstream.registry_versions(pin), 1)
        if pin.kind == "release-zip":
            tags = [t for t in upstream.release_tags(pin.source) if release_key(t) and same_scheme(t, pin.pinned)]
            return compare_version(pin, tags, 2)
        tags = sorted((t for t in upstream.release_tags(pin.source) if release_key(t)), key=release_key)
        if not tags:
            return Result(pin, "no-release", note="no upstream release")
        newest = tags[-1]
        if upstream.commit_contains(pin.source, pin.pinned, newest):
            return Result(pin, "current", newest, newest, f"includes {newest}")
        return Result(pin, "behind", newest, newest, f"does not include {newest}")
    except Exception as error:  # noqa: BLE001 - every lookup failure is reported
        return Result(pin, "lookup-failed", note=f"{type(error).__name__}: {error}")


STATUS_TEXT = {
    "current": "current",
    "behind": "**behind**",
    "newer-line": "current in its line",
    "not-exact": "**not exact**",
    "no-release": "no release",
    "lookup-failed": "**could not check**",
    "ignored": "not checked",
}


def summary(results: list[Result]) -> str:
    rows = [
        "## Upstream dependency pins",
        "",
        "Pins in `software/firmware/platformio.ini` compared with the latest upstream releases.",
        "",
        "| Dependency | Pinned | Latest in its line | Newest release | Status |",
        "| --- | --- | --- | --- | --- |",
    ]
    for result in results:
        pinned = result.pin.pinned[:12] if result.pin.kind == "git-commit" else result.pin.pinned
        status = STATUS_TEXT[result.status]
        if result.note:
            status += f" ({result.note})"
        rows.append(
            f"| `{result.pin.name}` | `{pinned}` | {result.latest_in_line or '–'} | "
            f"{result.newest or '–'} | {status} |"
        )
    rows += [
        "",
        f"ESP-IDF security advisories, by version: {ESP_IDF_ADVISORIES}",
        "",
    ]
    return "\n".join(rows)


def exit_status(results: list[Result]) -> int:
    if any(result.status in ("behind", "not-exact") for result in results):
        return 1
    if any(result.status == "lookup-failed" for result in results):
        return 2
    return 0


def main(argv: list[str] | None = None, upstream: Upstream | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--platformio", type=Path, default=PLATFORMIO_INI)
    args = parser.parse_args(argv)
    upstream = upstream or Upstream()
    text = args.platformio.read_text(encoding="utf-8")
    ignored = ignored_libraries(text)
    results = [check(pin, upstream, ignored) for pin in parse_pins(text)]
    report = summary(results)
    print(report)
    for result in results:
        if result.status == "behind":
            print(f"::error title=Dependency behind::{result.pin.name} {result.pin.pinned} -> {result.latest_in_line}")
        elif result.status == "not-exact":
            print(f"::error title=Dependency not pinned::{result.pin.name}")
        elif result.status == "lookup-failed":
            print(f"::warning title=Dependency not checked::{result.pin.name}")
    path = os.environ.get("GITHUB_STEP_SUMMARY")
    if path:
        with open(path, "a", encoding="utf-8") as handle:
            handle.write(report + "\n")
    return exit_status(results)


if __name__ == "__main__":
    sys.exit(main())
