# ADR 006: Device identity and compatibility matrix

Status: accepted (T1.1). Details: [multi-revision-compatibility.md](../architecture/multi-revision-compatibility.md).

## Context
Several original firmware versions and nRF versions exist in public reports; the platform family hosts other devices; we have access to a single unit. A version string is not an identity (the on-screen menu and the application descriptor may disagree, and `-dirty` builds exist).

## Decision
1. A device is described by an `openvelo.device-identity` document: board id, SoC/flash/PSRAM facts, original-firmware version **and application SHA-256**, partition-table and bootloader hashes, nRF version when known. It contains **no** personal or unit-identifying data; the validator rejects such fields.
2. A versioned compatibility matrix (`compat/compat.json`) maps identities to `tested`, `untested` or `refused`. Unknown combinations are refused for install and allowed for read-only diagnostics. Unknown identity fields never satisfy pinned fields.
3. `tested` requires the application SHA-256, a project test at a hardware gate H2-H4 with a date, and either a pinned nRF version or an explicit reason. Third-party reports can only justify `untested` or `refused`.
4. Install is allowed only for `tested` **and** verified backup **and** verified restore **and** the owner's explicit authorisation. No override.
5. More revisions and boards are added by board profile + matrix entries + host tests; support is promoted to `tested` one combination at a time through reviewed changes.
6. The reference implementation is `tools/check_compat.py` (Python, standard library only); the installer must match its behaviour and tests.

## Consequences
- The initial matrix has **no** `tested` entry; nothing can be installed until a combination is promoted.
- The nRF version is unreadable before an install by known means, so `tested` entries normally carry `nrf_unpinned_reason`; learning it earlier is open question O1.
- The matrix needs hosting and signing later (catalogue work).
