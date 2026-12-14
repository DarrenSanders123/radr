# Security

Report suspected vulnerabilities privately to support@researchanddesire.com.
Include the firmware version, a minimal reproduction, and the expected impact.
Do not post credentials, Wi-Fi passwords, device identifiers (MAC address,
device name or pairing codes) or unredacted serial logs in public issues. Test
only on a remote and a toy that are your own, never against another person's
device or live account.

We most want to hear about: Bluetooth control of the remote and of the toy it
drives, OSSM pairing and Wi-Fi sharing, the Wi-Fi setup portal, firmware
updates and their signed provenance, and the release workflows in `.github/`.

Development builds use an explicitly configured local server. Staging and
production builds update only over Wi-Fi from the dashboard. Public
verification keys identify signed releases, and the provenance test vector in
`.github/scripts/` is public test data; none of them are device credentials.
Access to an official service remains subject to that service's current
authorization requirements.
