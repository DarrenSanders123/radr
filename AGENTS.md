# AGENTS.md - RADR Wireless Remote

Guidance for agents working in this product repository.

## Repository Layout

- All software lives in `software/`. `software/firmware/` is the PlatformIO
  project: `platformio.ini`, `src/`, `include/`, `lib/`, `data/`, `test/`,
  `config/` (boards and `partition.csv`) and `ButtplugIO/` (protocol sources
  that `../scripts/convert.sh` turns into `data/`). Run `pio` commands there.
- `software/scripts/` holds image and protocol conversion, release, screen
  capture and rig (`hil/`) tooling; `software/dev/` is for local development
  services.
- `hardware/` holds `Print Files/`, `Photos/`, `pcb/`, `cad/`, `cables/`, and `bom.csv`.
- `developer-docs/` is the MkDocs developer site; `assembly-docs/` is the hub
  mirror described below.
- No GitHub Pages. Firmware releases publish only to Supabase: immutable
  releases, then the `master`, `production`, and `alpha` aliases.


## Technician Build PC

- Use the `$build-pc` skill for the Research + Desire Windows workstation that technicians use to build and flash devices for sale.
- Keep the workstation checkout on a clean, current `main`; preserve unexpected work with a stash or backup before synchronization.
- Repair build-machine tooling, dependencies, and caches there. Reproduce source defects there, but fix tracked code or project configuration in this development repository and land the correction through the normal branch workflow.

## Branch and Release Policy

These rules are the same in every R+D repository (rad-app, OSSM, LKBX, DTT, RADR and RadBLE) and apply to everyone who changes this one, people and coding agents alike. The repository's own details follow them.

### What `main` and `staging` mean

- **`main` is production.** What is on `main` is what customers get: the live dashboard, the published documentation and the firmware release line. Treat every merge into `main` as a release. Firmware has one more manual step after `main`; see "Firmware releases after `main`" below.
- **`staging` is release-candidate work.** It holds finished, reviewed work that is waiting to go to production. `staging` is promoted to `main` as a whole, in one same-repository `staging` → `main` pull request, so everything merged into `staging` reaches production at the next promotion. Nothing is left out at promotion time: keep `staging` ready to ship.

### Which pull request your work needs

1. **A hotfix opens a pull request into `main`.** A hotfix is an urgent fix for a problem in production. Branch from `origin/main`, keep the change to the fix itself, and open a ready-for-review pull request into `main`. After it merges, `main` is carried back into `staging`.
2. **A feature opens a pull request into `staging`.** Features, improvements, non-urgent repairs, refactors and tooling are feature work. Branch from `origin/staging` and open a ready-for-review pull request into `staging` once the work is complete, tested and meant to ship. It is checked and tested before it is merged into `staging`. `staging` is merged into `main` when a release is due; do not open or merge a `staging` → `main` promotion unless AJ asks for one.
3. **Experimental or unfinished work opens a draft pull request into `staging`.** Prototypes, concepts, spikes, hardware concepts, work that still needs design or testing, and anything nobody has agreed to ship stay in a **draft** pull request into `staging`. A draft is never merged. Mark it ready for review only when the work is finished and meant to ship; from then on it is feature work. If you are not sure whether work is ready, leave it as a draft.

Never merge a draft, and never merge experimental work into `staging` just to keep it somewhere: the next promotion takes it to production. A promotion has already carried experimental work into `main` this way.

### Firmware releases after `main`

A firmware merge into `main` does not reach customer devices by itself. It allocates the next version, then builds, signs and publishes an immutable `validating` candidate. Once the candidate passes validation it becomes the latest build, on the Internal channel that only R+D devices follow. A person then checks it and promotes it by hand on the admin firmware page: Alpha (early testers), then Beta (wider testing), then Production (all customers). Never skip, automate or work around that step.

### In this repository

- Persistent branches are lowercase `staging` and `main`. Fetch before branching.
- The firmware directory is the PlatformIO project in `software/firmware/` plus the conversion scripts `software/scripts/*.sh`. `FIRMWARE_PATHS` in `pr-firmware.yml` and `pr-target-policy.yml` and the `publish_firmware.yml` push paths define it; keep them in sync.
- Firmware feature work enters `staging` first: branch from `origin/staging` and open the PR into `staging`. Promote with a same-repository `staging` → `main` PR.
- A firmware hotfix goes to `main` directly from a `fix/<issue>` branch (an owner prefix such as `AJ/fix/<issue>` also works) started from `origin/main`. `PR target policy` refuses firmware changes into `main` from any other branch except the `staging` promotion, and counts both only from branches of this repository, never from a fork.
- `PR target policy` lets changes outside the firmware directory (documentation, hardware, BOMs, workflows) into either branch, and they need no build or hardware checks. The check does not choose the target for you; the rules above do. Documentation and BOM corrections for what already ships go to `main`, because the documentation site publishes from `main` only (see "Ohai Assembly Docs Contract" below); documentation for work that has not reached `main` waits until it has. A workflow or tool that is broken on `main` gets a hotfix. New hardware, workflow and tooling work is feature work for `staging`, and hardware concepts are experimental: keep them as drafts.
- Drafts are validated like ready pull requests: `pr-firmware.yml` runs when a pull request opens and on every push, not when it is marked ready. Each push to a firmware draft takes a turn on the shared Test Rig, so push a draft when you want it validated.
- On every push to `main` and once a day, `hotfix-sync.yml` merges `main` back into `staging` directly as `rad-version-control[bot]` (main wins documentation and the firmware version). It opens a non-draft `main` → `staging` PR only when staging changed the same code.
- Firmware versions are allocated only for merges into `main`: `publish_firmware.yml` runs `.github/scripts/allocate_version.sh` (identical in every firmware repository), commits `AUTO: Version bump main <version>` to `Version.h` and `version.json` as `rad-version-control[bot]`, then builds, signs and publishes the candidate. Staging merges allocate nothing. Never hand-edit the version.
- `rad-version-control[bot]` bypasses every branch ruleset so version bumps and syncs push directly.
- Squash feature and fix PRs into one focused commit with a concise, imperative title. Merge `staging` → `main` promotions and `main` → `staging` sync PRs with a merge commit; never squash or rebase them.
- Use matching branch names and linked pull requests for changes spanning RAD App or another firmware repository.
- Staging firmware reports the `staging` track and checks `https://staging.researchanddesire.com`. Main firmware reports `main` and checks `https://dashboard.researchanddesire.com`.
- Firmware is update-eligible only after its immutable Supabase artifacts and all required validation records verify. Missing hardware runners leave a release in `validating`; never bypass a gate.

## Supabase

- The only Supabase project agents and workflows address is `acjajruwevyyatztbkdf`. Name it explicitly in every remote operation; never infer a project from a URL, environment variable, cached CLI link, neighboring repository or prior conversation.
- Workflows never read the organization secret `SUPABASE_ACCESS_TOKEN` (a Supabase management token) or any other Supabase key that is not bound to a protected environment; `.github/scripts/test_hil_evidence.py` fails if a workflow reads one.
- The legacy alias workflows (`release_alpha.yml`, `release_production.yml`, `registry_rebuild.yml`) are the only ones that hold a Supabase credential: `FIRMWARE_ALIAS_SUPABASE_TOKEN`, a secret of the `firmware-staging` and `firmware-production` environments only, given only to the step that runs the Supabase CLI or `rebuild_registry.sh`. Never make it a repository or organization secret.
- Firmware releases reach it only through the dashboard firmware API. PR hardware evidence videos go to its private `hil-evidence` bucket through the dashboard: `/api/internal/firmware/v1/pr-evidence` signs uploads and links for the PR workflow attempt's GitHub OIDC identity, inside that attempt's own folder.

## Wi-Fi Firmware Updates

- A RADR installs a Wi-Fi update only when the release's signed provenance verifies and covers exactly what the dashboard offers (`provenance::stageUpdate` and `checkSignedOffer` in `lib/FirmwareUpdateProtocol`): a token from the release key of the offered track for device type `radr`, hardware variant `default`, the offered version, build and kind, the application image and, when the offer has one, the filesystem image (claims `filesystemSha256` and `filesystemSizeBytes`). Each image is downloaded against the signed hash and size (`installSignedArtifact`), filesystem first as before. A refusal is logged as `Refusing firmware update release=... version=...: <reason>` and the Update page says the update could not be verified. Never add an install path that skips these checks.
- An older signed release (a rollback set on the admin firmware page) installs like a newer one. A release whose provenance does not sign its filesystem image (every release published before the publisher signed one) is refused; to go back to that code, release it again under a new version.
- Artifacts download only from the dashboard's Storage hosts, `acjajruwevyyatztbkdf.supabase.co` (production) and `meuaxbjzqrszxdvmacug.supabase.co` (staging), on every build (`TRUSTED_ARTIFACT_HOSTS`): the control plane can move a remote to the other track. Moving firmware Storage to another host needs a firmware release that trusts it first.
- `publish_immutable_firmware.py` signs the filesystem image with the application, publishes every release with its provenance and fails when the control plane will not take it. It and `download_verified_release.py` send the publish token only to the fixed dashboard hosts.
- `.github/scripts/firmware_provenance_test_vector.json` is signed by a throwaway key (kid `rd-fw-test-vector-2026-11-04`, private half destroyed), never a release key. Tests trust its `publicKeyPem` explicitly; the release trust maps in the scripts and `FirmwareProvenance.h` must never list it. `test/security_firmware_provenance` signs with keys it makes for each run. Never sign test data with a release key.

## Workflow Security

- `publish_firmware.yml` publishes only from `main` and deploys only `firmware-production`; manual runs from other branches are skipped. Release secrets live in environments. `firmware-production` (branch `main`) holds `FIRMWARE_PUBLISH_TOKEN`, `FIRMWARE_PROVENANCE_SIGNING_KEY_PEM`, `FIRMWARE_ALIAS_SUPABASE_TOKEN` and `RAD_VERSION_CONTROL_PRIVATE_KEY` (for the version bump). `firmware-staging` (branch `staging`) serves only `release_alpha.yml`: `FIRMWARE_PUBLISH_TOKEN` and `FIRMWARE_ALIAS_SUPABASE_TOKEN`. `version-control` (branch `main`, `deployment: false` so it records no deployments) holds `RAD_VERSION_CONTROL_PRIVATE_KEY` for `hotfix-sync.yml` and `trigger-assembly-docs.yml`. Org-level: the `RAD_VERSION_CONTROL_APP_ID` variable and, until it moves to these environments, `RAD_VERSION_CONTROL_PRIVATE_KEY`.
- A job that reads the App key runs only from `main`, declares one of those environments and mints its token with named `permission-*` inputs. Pull-request workflows read no secret. Each step gets only the secrets it uses, never a whole job: PlatformIO steps see none, and the signing key reaches only `publish_immutable_firmware.py`. Workflows set `permissions:` at the top with no write access and grant writes per job.
- Pin every workflow action by full commit SHA with its version in a comment, and tools by exact version (PlatformIO as in `pr-firmware.yml`; the Supabase CLI at 2.122.1, the last 2.x, which targets `SUPABASE_PROJECT_ID` by default). Pass inputs and step outputs to scripts through `env:`, never `${{ }}` inside `run:`, and validate release inputs (a `release_id` is a UUID) before using them.
- The queue jobs that run `firmware_queue.py` send their `GITHUB_TOKEN` to the dashboard queue as `X-GitHub-Token`; keep them read-only (`id-token: write` only mints the OIDC proof).
- `public-checks.yml` runs actionlint, zizmor (`.github/zizmor.yml`, each ignore with its reason), `.github/scripts/test_workflow_secrets.py` and a gitleaks scan of the commits a pull request adds (`.gitleaks.toml`). Dependabot proposes new action pins and security updates for `software/scripts/hil/requirements.txt` into `staging`; the reviewed `hardware-run.yml` pin changes only by hand.
- Keep every pin in `software/firmware/platformio.ini` exact: a registry version or a full commit hash. `dependency-pins.yml` compares them with the latest upstream releases every Monday and fails when one is behind a newer release of its own line (same major version; same first two numbers for the platform); its job summary lists every pin.
- `supabase/.temp/` (Supabase CLI link state) is never tracked. Security reports follow `SECURITY.md`.

## Memory Rules (RAD-2158)

- The RADR never opens a TLS socket while NimBLE is initialised. NimBLE plus the RAD BLE service cost ~100 KB of internal RAM at boot and a TLS handshake needs ~50 KB in one block; the largest free block with BLE up is ~24 KB. Network jobs about the OSSM (pairing, update) run on the OSSM over a BLE trigger; the RADR's own OTA tears BLE down first.
- Every task on an internal-RAM stack is created through `createInternalTask` (or `startTask`) so an out-of-memory condition logs the heap state and shows on screen. Never call `xTaskCreate*` bare and drop the result.
- Boot logs `[MEM] boot after BLE init: ... largest=...` at error level. A release whose largest block is below `RADR_MIN_LARGEST_BLOCK` (24 KB; measured 31.7 KB at boot on 2026-09-08) on the desk unit must not be promoted; record the number in the release PR.

## Wi-Fi Setup Portal

- The setup network "RADR Setup" is WPA2 with a new random password for every portal (`software/firmware/src/services/setupPortalPolicy.h`), shown on the screen and in its QR code. Never start it without one.
- Only the root page, the network form, its save and Exit are served; WiFiManager's other routes answer 404 (`setupPortalRoutes.cpp`, covered by `test_setup_portal`). Firmware installs only through the verified network update.
- The portal closes after five minutes without a browser request, on Exit, and when its page is left; the page then returns to Settings (`wifi_portal_closed`).
- It opens only on the remote's own Right button (`pressedByHand`); Bluetooth requests never open it.

## Bluetooth Control

- Holding the RAD BLE control lease never lets an app act on its own. Every operation that is not read-only goes through `checkBleControlConsent` (`src/services/bleControl.cpp`): rad-ble's `authorizeHandler` (`authorizeBleAccess` in `src/services/rad_ble.cpp`) calls it before every operation that needs the lease, the library's own `wifi.*`, `device.name`, `system.restart` and `ota.*` included, and `handleCommand` checks again. `prepareOta` (direct OTA and `system.restart`) requires `bleControlApproved()`. A person approves the lease on the RADR's "Allow Bluetooth control?" prompt (`ble_consent` state), which opens only from the main menu, settings or device list with the screen awake. Do not add a control path, state target or library hook that skips it, and keep `lib/BleControlGuard` covered by `test_ble_control_guard`.
- Approved apps raise speed, stroke, depth and the dials through `limitBleRaise` only; lowering is never limited.
- The RAD BLE server is open in every build (`initRadBle`, `RADR_BLE_PAIRING` in `services/blePairing.h`, 0 by default): the factory flasher and the rigs cannot press a remote's button to pair. With `-D RADR_BLE_PAIRING=1` it runs `Security::Paired` and Settings shows Bluetooth Pairing and Forget Bluetooth: only phones and computers paired by passkey use it, and pairing does not replace the consent prompt. The pairing window opens only on the Bluetooth Pairing page (`ble_pairing`), entered and reopened only with `pressedByHand`, and leaving the page closes it; never open it from a Bluetooth request, a timer or another state. The pairing callbacks run on the NimBLE host task and only update `ble_pairing::Tracker` (`lib/BleControlGuard`, covered by `test_ble_control_guard`) and post `ble_pairing_changed`. Forget Bluetooth removes every bond, the OSSM's included.
- `RADBLE_LOG_PASSKEY` (prints the code), `RADR_BLE_PAIRING_BENCH_HOOK` (serial `ble-pair` and `ble-forget`) and `RADR_BENCH_BUTTON_HOOK` (serial `bench-dial`, `bench-press` and friends, `services/benchButtons.h`, which turn the dial and press the buttons as a hand does) are for development bench builds only; `services/blePairing.cpp` and `services/benchButtons.cpp` refuse to build them without `VERSIONDEV`. Never add them to a staging or production profile. `software/scripts/radr_ossm_pair_bench.py` uses them to check OSSM pairing on the Test Rig.
- NimBLE's bond and subscription store is small and fixed (3 bonds, 8 subscriptions in the precompiled configuration). `installBleStoreGuard` keeps a full subscription table from unpairing another device; keep it installed before `NimBLEDevice::init`.

## OSSM Pairing and Wi-Fi Sharing

- The RADR sends its Wi-Fi name and password to an OSSM only from Share Wi-Fi pressed on the remote's own Right button (`pressedByHand`), and only to an OSSM that reports `"security":"paired"` over a link encrypted with a key from code pairing (`Device::canShareWiFi`, `ossm_link::maySendWifiPassword`). An OSSM on older, open firmware never gets it; it sets up Wi-Fi itself. Never share on connect or on joining a network, and never log the value.
- An OSSM in Paired mode is paired in `OSSM::secureLink` before anything is subscribed: the stored bond, or passkey entry inside `radble::CentralPairingScope` with the code the person types (`services/linkPairing.h`). The client callbacks never answer for the person: no fixed passkey, numeric comparison refused. Pair and every code digit take only a press of the remote's own button.
- Keep `test_ossm_link_security`, `test_passkey_entry` and `test_ossm_wifi_share` covering these rules.

## Logs, Diagnostics and the State Machine Lock

- The BLE scan logs only supported devices, by service and RSSI, never an advertised name; other people's devices are not logged at all.
- `device.firmwareProvenance` over Bluetooth is a summary (origin, key id, provenance id, image hash, empty `compactJws`). The signed token goes to the dashboard with the update check only.
- The staging observer (`services/radHil.cpp`) recognises the bench network by the SHA-256 of its name (`services/radHilReport.h`, `test_rad_hil_report`) and reports `192.0.2.1` for any usable station address. Keep the bench network's name and the unit's address out of source and logs.
- The state machine lock (`utils/RecusiveMutex.h`, `utils/waitingLock.h`, `test_state_machine_lock`) never lets an event through without it: it waits for as long as another task holds it and logs the holder every five seconds. So the NimBLE host task never calls `process_event` (hand the event to the timer task with `xTimerPendFunctionCall`), and no action waits without a limit for a task that processes events.

## Development Safety

- Keep stable eFuse identity, update protocol, filesystem/application ordering, and rollback behavior covered by native tests.
- The RADR pins rad-ble by full commit hash in `platformio.ini`. From rad-ble 2.0.0 direct OTA installs only signed releases: `Config::otaVerification` names hardware variant `default` and the build's own track (`directOta::verificationTrack`). Never define `RADBLE_ALLOW_UNSIGNED_OTA` in a staging or production profile.
- Staging and production builds never offer the RAD BLE direct OTA channels (`CHANNEL_APPLICATION_OTA`, `CHANNEL_FILESYSTEM_OTA`); they update only over Wi-Fi from the dashboard. Only development builds (track `dev`) keep them (`src/services/directOtaPolicy.h`, `test_direct_ota_policy`). Do not turn them back on for a release track without AJ's approval.
- Never commit credentials, local build products, or generated secrets.

## PR hardware validation

- PRs into `staging` or `main` that change the firmware directory, or the validation tooling (`software/scripts/hil/`, `pr-firmware.yml`, `hardware-run.yml`, `.github/scripts/hil_evidence.py`), build every hardware variant and run the exact staging bundle for the PR merge SHA on the shared Test Rig. Other PRs skip both; `Build validation` and `Hardware validation` then pass without work.
- `PR target policy`, `Build validation` and `Hardware validation` are required on `staging` and `main`.
- The rig records the product's camera for the whole run; `Hardware evidence` comments on the PR with each device's video and result, pass or fail. Video never decides a result.
- Merging a firmware change into `main` allocates the next version and publishes a signed candidate through `publish_firmware.yml`; staging merges do not.
- Firmware bundles and hardware evidence are Actions artifacts, never tracked files.
- The reviewed harness and fixture inventory live outside the runner work directory.
- Never infer product identity or flash capacity from a COM port or advertising name.
- Follow software/scripts/hil/README.md for enrollment, shared-device locks, and rollout.
- When dashboard admission is enabled, PRs and merged firmware candidates share one priority queue. The rig finishes the active run before starting the next. Hold fixtures through `rig_lock`. A reviewed PR can still preempt a manual bench session. Its OSSM guard checks, including latch recovery before flashing, still apply.
- Mirror the shared PR harness files in `software/scripts/hil/` across LKBX, DTT, OSSM and RADR. Install the dedicated release queue worker from LKBX with `install-release-queue.ps1`.
- Keep Wi-Fi credentials, fixture identities, and raw device logs outside the repository.
- A missing device or incomplete three-minute observation must fail validation.

## Development display capture

- Development builds expose the read-only USB `screen` command; staging and production omit it.
- Follow developer-docs/docs/development/screen-capture.md; use the display mutex for snapshots and keep serial transmission outside it.
- Preserve the capture mirror when adding TFT bulk drawing paths. Keep capture files outside Git.

## Serial identity

- All firmware tracks expose the read-only boot/`info` identity described in developer-docs/docs/development/serial-identity.md.
- Keep one serial input reader; development screen commands register with it.
- Report target memory and measured memory separately; a label never authorizes flashing or motion.

## Ohai Assembly Docs Contract

- `assembly-docs/` on `main` is the authoritative source for the RADR pages on ohai.researchanddesire.com. The rad-app hub (`scripts/assembly-sync/config.json` in researchanddesire/rad-app) imports it main to main only and merges the import automatically. Staging is never synced; for documentation, `main` always wins.
- `.github/workflows/trigger-assembly-docs.yml` notifies the hub on pushes to `main` that touch `assembly-docs/**`, and the hub also polls hourly. There is no checkpoint file.
- Every change to `assembly-docs/` on `main`, including deletions, reaches the live site within minutes without review. Do not delete or move written documentation without AJ's approval, and do not rewrite `main` history.
- Page files are `.mdx` without a language suffix; the hub publishes them as `docs/radr/<page>.en.mdx`. Translations live in researchanddesire/assembly-docs.
- Keep `assembly-docs/_bom/source.json` and `bom.json` consistent with `_bom/bom.csv`: `bom.json` is the source fields plus the parsed columns and rows. The hub rejects stale or mismatched BOM data.

## BOM And Cable Rules

- `hardware/bom.csv` is the product-level BOM source and is human-owned.
- Use the fixed RAD 12-column BOM header and only canonical category codes.
- Use the en dash `–` for empty values; do not leave blank cells.
- Product BOMs list cable harnesses as top-level assemblies.
- Detailed cable BOMs belong to Wireviz output. Link generated `.bom.tsv`
  artifacts from assembly docs instead of copying child cable BOM rows into
  `hardware/bom.csv`.
- Do not commit generated assembly-site output, rendered BOM HTML, `.DS_Store`,
  `cable-export/`, or generated cable render outputs.

## Workflow

- Do not auto-commit changes unless explicitly asked.
- Keep changes reviewable and scoped to the request.
- Prefer existing project patterns over new abstractions.
