"""Workflow secrets stay scoped and every action stays pinned.

RAD_VERSION_CONTROL_PRIVATE_KEY mints tokens that push past branch rules, so
only jobs that run from main and declare an environment holding it may read
it, and every token they mint asks for named permissions only. Release and
alias secrets reach only the steps that use them, never a PlatformIO build,
and workflow inputs reach shell scripts only through environment variables.
The jobs that hand their GitHub token to the dashboard queue stay read-only.
"""

import re
import unittest
from pathlib import Path

WORKFLOWS = Path(__file__).resolve().parents[1] / "workflows"
APP_KEY = "secrets.RAD_VERSION_CONTROL_PRIVATE_KEY"
# version-control: main only (sync and hub notification).
# firmware-production: main only (version bump and candidate publish).
APP_KEY_ENVIRONMENTS = {"version-control", "firmware-production"}
MAIN_ONLY = "github.ref == 'refs/heads/main'"
PINNED = re.compile(r"uses: [\w.-]+/[\w./-]+@[0-9a-f]{40}(\s|$)")
VERSION_COMMENT = re.compile(r"@[0-9a-f]{40} # v\d+(\.\d+)*$")
# RADR release builds embed no secret: PlatformIO steps see none.
BUILD_SECRETS: set[str] = set()
RELEASE_SECRETS = ("FIRMWARE_PUBLISH_TOKEN", "FIRMWARE_PROVENANCE_SIGNING_KEY_PEM")
# The only steps that receive the value of a release secret.
RELEASE_SECRET_STEPS = {
    ("publish_firmware.yml", "Allocate and commit next version"): {"FIRMWARE_PUBLISH_TOKEN"},
    ("publish_firmware.yml", "Publish validating release"): set(RELEASE_SECRETS),
    ("finalize_release.yml", "Verify persisted release gates"): {"FIRMWARE_PUBLISH_TOKEN"},
    ("release_alpha.yml", "Download and verify immutable release"): {"FIRMWARE_PUBLISH_TOKEN"},
    ("release_production.yml", "Download and verify immutable release"): {"FIRMWARE_PUBLISH_TOKEN"},
}
ALIAS_SECRET = "FIRMWARE_ALIAS_SUPABASE_TOKEN"
# The only steps that receive the legacy alias storage token.
ALIAS_SECRET_STEPS = {
    ("release_alpha.yml", "Replace explicit alpha alias"),
    ("release_production.yml", "Replace production Supabase aliases"),
    ("registry_rebuild.yml", "Rebuild registry from bucket contents"),
}
# Jobs whose checkout keeps the default token, because a later step pushes
# with it. They upload no artifacts.
PUSHING_CHECKOUTS = {("hotfix-sync.yml", "sync"), ("finalize_release.yml", "tag")}
# firmware_queue.py sends the job token to the dashboard queue (X-GitHub-Token).
QUEUE_JOBS = {
    ("pr-firmware.yml", "queue_admission"),
    ("pr-firmware.yml", "queue_observer"),
    ("pr-firmware.yml", "queue_evidence"),
    ("pr-queue-reconcile.yml", "reconcile"),
}
QUEUE_PERMISSIONS = {
    "contents": "read",
    "actions": "read",
    "pull-requests": "read",
    "id-token": "write",
}


def workflows() -> list[Path]:
    return sorted(WORKFLOWS.glob("*.yml"))


def jobs(text: str) -> dict[str, str]:
    body = text.split("\njobs:\n", 1)[1]
    parts = re.split(r"^  ([A-Za-z0-9_-]+):[ \t]*$", body, flags=re.MULTILINE)
    return dict(zip(parts[1::2], parts[2::2]))


def environment(job: str) -> str | None:
    match = re.search(
        r"^    environment:[ \t]*(\S.*)?$\n?((?:^      .*\n?)*)", job, flags=re.MULTILINE
    )
    if not match:
        return None
    if match.group(1):
        return match.group(1).strip()
    name = re.search(r"^      name:\s*(\S+)\s*$", match.group(2), flags=re.MULTILINE)
    return name.group(1) if name else None


def job_condition(job: str) -> str:
    match = re.search(r"^    if:\s*(.+)$", job, flags=re.MULTILINE)
    return match.group(1) if match else ""


def job_permissions(job: str) -> dict[str, str] | None:
    match = re.search(r"^    permissions:[ \t]*(\S.*)?$\n?((?:^      .*\n?)*)", job, flags=re.MULTILINE)
    if not match:
        return None
    if match.group(1):
        return {} if match.group(1).strip() == "{}" else {"*": match.group(1).strip()}
    return dict(re.findall(r"^      ([a-z-]+):\s*(\S+)\s*$", match.group(2), flags=re.MULTILINE))


def workflow_permissions(text: str) -> dict[str, str] | None:
    match = re.search(r"^permissions:[ \t]*(\S.*)?$\n?((?:^  .*\n?)*)", text, flags=re.MULTILINE)
    if not match:
        return None
    if match.group(1):
        return {} if match.group(1).strip() == "{}" else {"*": match.group(1).strip()}
    return dict(re.findall(r"^  ([a-z-]+):\s*(\S+)\s*$", match.group(2), flags=re.MULTILINE))


def steps(job: str) -> list[str]:
    return re.split(r"^      - ", job, flags=re.MULTILINE)[1:]


def step_name(step: str) -> str:
    """The step's own name: on its first line or at its key indentation."""
    match = re.search(r"\A(?:name:|(?:.*\n)*?        name:)[ \t]*(.+)$", step, flags=re.MULTILINE)
    return match.group(1).strip() if match else step.splitlines()[0]


def steps_using(job: str, action: str) -> list[str]:
    return [step for step in steps(job) if f"uses: {action}@" in step]


def job_header(job: str) -> str:
    return re.split(r"^    steps:", job, flags=re.MULTILINE)[0]


def top_level_env(text: str) -> str:
    match = re.search(r"^env:\n((?:^  .*\n?)*)", text, flags=re.MULTILINE)
    return match.group(1) if match else ""


def triggers(text: str) -> str:
    return text.split("\non:\n", 1)[1].split("\n\n", 1)[0]


def reads_secret(text: str) -> bool:
    """Whether any expression in the text reads a secret."""
    return bool(re.search(r"\$\{\{[^}]*\bsecrets\.", text))


def secret_values(text: str) -> set[str]:
    """Secrets whose value is handed over, not only tested for presence."""
    return set(re.findall(r"\$\{\{\s*secrets\.([A-Z0-9_]+)\s*\}\}", text))


def run_blocks(text: str) -> list[tuple[int, str]]:
    """Every run: script with the line it starts on."""
    lines = text.splitlines()
    blocks, index = [], 0
    while index < len(lines):
        match = re.match(r"^(\s*)(?:- )?run:\s*(.*)$", lines[index])
        if not match:
            index += 1
            continue
        indent, block, end = len(match.group(1)), [match.group(2)], index + 1
        if match.group(2) in ("", "|", "|-", ">", ">-"):
            while end < len(lines) and (
                not lines[end].strip()
                or len(lines[end]) - len(lines[end].lstrip()) > indent
            ):
                block.append(lines[end])
                end += 1
        blocks.append((index + 1, "\n".join(block)))
        index = end
    return blocks


# Installs the PlatformIO package itself (not a tool from ~/.platformio).
PLATFORMIO_INSTALL = r"pip install[^\n]*?(?<![\w./-])platformio(?![\w/-])[^\n]*"


def runs_platformio(step: str) -> bool:
    return bool(re.search(r"\bpio (run|test|check|pkg)\b|" + PLATFORMIO_INSTALL, step))


class VersionControlKeyTests(unittest.TestCase):
    def app_key_jobs(self):
        found = []
        for workflow in workflows():
            text = workflow.read_text()
            for name, job in jobs(text).items():
                if APP_KEY in job:
                    found.append((workflow.name, name, job, text))
        return found

    def test_the_key_is_used_where_expected(self):
        self.assertEqual(
            sorted((workflow, name) for workflow, name, _, _ in self.app_key_jobs()),
            [
                ("hotfix-sync.yml", "sync"),
                ("publish_firmware.yml", "publish"),
                ("trigger-assembly-docs.yml", "notify"),
            ],
        )

    def test_only_main_jobs_in_a_protected_environment_read_the_key(self):
        for workflow, name, job, _ in self.app_key_jobs():
            with self.subTest(workflow=workflow, job=name):
                self.assertIn(environment(job), APP_KEY_ENVIRONMENTS)
                self.assertIn(MAIN_ONLY, job_condition(job))

    def test_the_version_control_environment_records_no_deployment(self):
        for workflow, name, job, _ in self.app_key_jobs():
            if environment(job) == "version-control":
                with self.subTest(workflow=workflow, job=name):
                    self.assertRegex(job_header(job), r"(?m)^      deployment: false$")

    def test_pull_request_workflows_never_read_a_secret(self):
        for workflow in workflows():
            text = workflow.read_text()
            with self.subTest(workflow=workflow.name):
                if "pull_request" in triggers(text):
                    self.assertNotIn(APP_KEY, text)
                    self.assertFalse(reads_secret(text))

    def test_app_tokens_are_pinned_and_ask_for_named_permissions(self):
        for workflow, name, job, _ in self.app_key_jobs():
            token_steps = steps_using(job, "actions/create-github-app-token")
            with self.subTest(workflow=workflow, job=name):
                self.assertEqual(len(token_steps), 1)
                step = token_steps[0]
                self.assertRegex(step, PINNED)
                self.assertRegex(step, r"\n\s+permission-[a-z-]+: (read|write)\n")

    def test_each_app_token_asks_for_what_its_job_needs(self):
        expected = {
            ("trigger-assembly-docs.yml", "notify"): [("contents", "write")],
            ("publish_firmware.yml", "publish"): [("contents", "write")],
            ("hotfix-sync.yml", "sync"): [
                ("contents", "write"),
                ("pull-requests", "write"),
                ("workflows", "write"),
            ],
        }
        for (workflow, name), permissions in expected.items():
            job = jobs((WORKFLOWS / workflow).read_text())[name]
            step = steps_using(job, "actions/create-github-app-token")[0]
            with self.subTest(workflow=workflow):
                self.assertEqual(re.findall(r"permission-([a-z-]+): (read|write)", step), permissions)

    def test_the_version_token_reaches_only_the_version_push(self):
        job = jobs((WORKFLOWS / "publish_firmware.yml").read_text())["publish"]
        users = [step for step in steps(job) if "steps.version_token.outputs.token" in step]
        self.assertEqual([step_name(step) for step in users], ["Allocate and commit next version"])
        self.assertIn("bash .github/scripts/allocate_version.sh", users[0])
        for checkout in steps_using(job, "actions/checkout"):
            self.assertIn("persist-credentials: false", checkout)
            self.assertNotIn("token:", checkout)
        # Minted after the checkout and the pull request lookup, right before the push.
        names = [step_name(step) for step in steps(job)]
        token = names.index("Generate version-control token")
        self.assertEqual(names[token + 1], "Allocate and commit next version")
        self.assertGreater(token, names.index("Resolve merged PR title"))

    def test_publishing_runs_only_from_main_in_production(self):
        text = (WORKFLOWS / "publish_firmware.yml").read_text()
        job = jobs(text)["publish"]
        self.assertEqual(environment(job), "firmware-production")
        self.assertIn(MAIN_ONLY, job_condition(job))
        self.assertEqual(workflow_permissions(text), {"contents": "read"})
        self.assertNotIn("write", job_permissions(job).values())

    def test_fix_branches_count_only_from_this_repository(self):
        policy = (WORKFLOWS / "pr-target-policy.yml").read_text()
        fix_rule = next(line for line in policy.splitlines() if "fix/.+" in line)
        self.assertIn('"$HEAD_REPOSITORY" == "$BASE_REPOSITORY"', fix_rule)


class PinningTests(unittest.TestCase):
    def test_every_action_is_pinned_to_a_commit(self):
        for workflow in workflows():
            for number, line in enumerate(workflow.read_text().splitlines(), 1):
                if not re.match(r"^\s*(- )?uses:", line):
                    continue
                uses = line.strip().removeprefix("- ")
                with self.subTest(workflow=workflow.name, line=number):
                    # A local reusable workflow comes from the same commit.
                    if uses.startswith("uses: ./"):
                        continue
                    self.assertRegex(uses, PINNED)
                    # Third-party pins name their release for Dependabot and
                    # reviewers. The reviewed rig workflow pin is a commit, and
                    # hardware-run.yml runs only as that reviewed commit, so
                    # this copy is left as it was reviewed.
                    if not uses.startswith("uses: researchanddesire/") and workflow.name != "hardware-run.yml":
                        self.assertRegex(uses, VERSION_COMMENT)

    def test_tools_are_pinned_to_exact_versions(self):
        for workflow in workflows():
            text = workflow.read_text()
            with self.subTest(workflow=workflow.name):
                for install in re.findall(PLATFORMIO_INSTALL, text):
                    self.assertRegex(install, r"platformio==\d+(\.\d+)+")
                self.assertNotRegex(text, r"--upgrade platformio")
                for version in re.findall(
                    r"supabase/setup-cli@.*\n(?:\s+#.*\n)*\s+with:\n(?:\s+#.*\n)*\s+version:\s*(\S+)", text
                ):
                    self.assertRegex(version, r"^\d+\.\d+\.\d+$")
                if "supabase/setup-cli@" in text:
                    self.assertRegex(text, r"supabase/setup-cli@[^\n]*\n\s+with:\n(?:\s+#.*\n)*\s+version: \d")

    def test_platformio_matches_the_pull_request_build(self):
        versions = {
            workflow.name: set(re.findall(r"platformio==(\S+)", workflow.read_text()))
            for workflow in workflows()
        }
        expected = versions["pr-firmware.yml"]
        self.assertEqual(len(expected), 1)
        for workflow, found in versions.items():
            if found:
                with self.subTest(workflow=workflow):
                    self.assertEqual(found, expected)

    def test_every_workflow_sets_its_token_permissions(self):
        for workflow in workflows():
            with self.subTest(workflow=workflow.name):
                permissions = workflow_permissions(workflow.read_text())
                self.assertIsNotNone(permissions)
                # Write access is granted per job, where it is needed.
                self.assertNotIn("write", permissions.values())
                self.assertNotIn("*", permissions)


class SecretScopeTests(unittest.TestCase):
    def test_no_workflow_or_job_holds_a_secret_for_all_its_steps(self):
        for workflow in workflows():
            text = workflow.read_text()
            with self.subTest(workflow=workflow.name):
                self.assertFalse(reads_secret(top_level_env(text)))
                self.assertNotRegex(text, r"(?m)^\s+secrets: inherit\s*$")
            for name, job in jobs(text).items():
                with self.subTest(workflow=workflow.name, job=name):
                    self.assertFalse(reads_secret(job_header(job)))

    def test_platformio_steps_see_only_the_build_credential(self):
        for workflow in workflows():
            for name, job in jobs(workflow.read_text()).items():
                for step in steps(job):
                    if not runs_platformio(step):
                        continue
                    with self.subTest(workflow=workflow.name, job=name, step=step.splitlines()[0]):
                        secrets = set(re.findall(r"secrets\.[A-Z0-9_]+", step))
                        self.assertLessEqual(secrets, BUILD_SECRETS)
                        self.assertNotIn("steps.version_token", step)

    def test_release_secrets_reach_only_the_steps_that_use_them(self):
        seen = set()
        for workflow in workflows():
            for job in jobs(workflow.read_text()).values():
                for step in steps(job):
                    found = secret_values(step) & set(RELEASE_SECRETS)
                    if not found:
                        continue
                    key = (workflow.name, step_name(step))
                    with self.subTest(workflow=workflow.name, step=key[1]):
                        self.assertIn(key, RELEASE_SECRET_STEPS)
                        self.assertEqual(found, RELEASE_SECRET_STEPS[key])
                        self.assertFalse(runs_platformio(step))
                    seen.add(key)
        self.assertEqual(seen, set(RELEASE_SECRET_STEPS))

    def test_the_alias_token_reaches_only_the_storage_steps(self):
        seen = set()
        for workflow in workflows():
            for job in jobs(workflow.read_text()).values():
                for step in steps(job):
                    if ALIAS_SECRET not in secret_values(step):
                        continue
                    key = (workflow.name, step_name(step))
                    with self.subTest(workflow=workflow.name, step=key[1]):
                        self.assertIn(key, ALIAS_SECRET_STEPS)
                        self.assertEqual(secret_values(step), {ALIAS_SECRET})
                        self.assertNotIn("python", step)
                    seen.add(key)
        self.assertEqual(seen, ALIAS_SECRET_STEPS)

    def test_signing_steps_do_not_build(self):
        for workflow in workflows():
            for name, job in jobs(workflow.read_text()).items():
                for step in steps(job):
                    if "FIRMWARE_PROVENANCE_SIGNING_KEY_PEM" not in secret_values(step):
                        continue
                    with self.subTest(workflow=workflow.name, job=name, step=step.splitlines()[0]):
                        self.assertIn("publish_immutable_firmware.py", step)
                        self.assertFalse(runs_platformio(step))

    def test_checkouts_keep_no_credentials_unless_their_job_pushes(self):
        for workflow in workflows():
            for name, job in jobs(workflow.read_text()).items():
                for checkout in steps_using(job, "actions/checkout"):
                    with self.subTest(workflow=workflow.name, job=name):
                        if (workflow.name, name) in PUSHING_CHECKOUTS:
                            self.assertNotIn("actions/upload-artifact", job)
                        else:
                            self.assertIn("persist-credentials: false", checkout)

    def test_scripts_read_inputs_only_through_the_environment(self):
        for workflow in workflows():
            for line, block in run_blocks(workflow.read_text()):
                with self.subTest(workflow=workflow.name, line=line):
                    self.assertNotIn("${{", block)

    def test_release_inputs_are_validated_before_use(self):
        check = '"$RELEASE_ID" =~ ^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$'
        uses = {
            "finalize_release.yml": "curl ",
            "release_alpha.yml": "download_verified_release.py",
            "release_production.yml": "download_verified_release.py",
        }
        for workflow, first_use in uses.items():
            text = (WORKFLOWS / workflow).read_text()
            with self.subTest(workflow=workflow):
                self.assertIn(check, text)
                self.assertLess(text.index(check), text.index(first_use))
                self.assertIn("RELEASE_ID: ${{ inputs.release_id }}", text)


class QueueTokenTests(unittest.TestCase):
    """The dashboard queue receives the job token, so it must stay read-only."""

    def queue_jobs(self):
        found = {}
        for workflow in workflows():
            text = workflow.read_text()
            for name, job in jobs(text).items():
                if ".github/scripts/firmware_queue.py" in "".join(block for _, block in run_blocks(job)):
                    found[(workflow.name, name)] = (job, text)
        return found

    def test_the_queue_client_runs_only_where_expected(self):
        self.assertEqual(set(self.queue_jobs()), QUEUE_JOBS)

    def test_queue_jobs_hold_read_only_tokens(self):
        for (workflow, name), (job, text) in self.queue_jobs().items():
            with self.subTest(workflow=workflow, job=name):
                self.assertEqual(job_permissions(job), QUEUE_PERMISSIONS)
                self.assertNotIn("write", workflow_permissions(text).values())
                self.assertIn("X-GitHub-Token", job_header(job))


if __name__ == "__main__":
    unittest.main()
