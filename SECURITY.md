# Security

OpenVelo runs on a bike computer: it reads a GNSS receiver, ANT+ sensors, a touch screen and Wi-Fi, and it can rewrite its own application slot after a signed update. Please report anything that could harm a device or its owner.

**Report privately**, not in a public issue: use "Report a vulnerability" on the Security tab of this repository. Include the version, what you did and what happened. This is a small volunteer project: we answer as soon as we can, with no promised time.

Of particular interest: bypassing the signature check of the self-update, writing outside `openvelo/` on the device's eMMC or outside our application slot, reading data through the phone transfer page without the owner's action, and anything that stops the original firmware from being restored.

Supported: the latest release only. As stated in the README, the software comes with no warranty.

Please do not attach vendor firmware images, device backups or personal data.
