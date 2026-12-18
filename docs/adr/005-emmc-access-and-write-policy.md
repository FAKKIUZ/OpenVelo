# ADR 005: eMMC access and write policy

Status: accepted (T1.1). Details: [emmc-file-policy.md](../architecture/emmc-file-policy.md).

## Context
The eMMC is shared with the original firmware, which keeps writing rides and logs to it and holds the user's maps and settings. FAT has no journal. Desktop (over USB mass storage) and firmware are the two writers. The project lead requires that original data is never modified, formatted or deleted by us, and that no device operation happens before a verified backup, a verified restore procedure and explicit authorisation.

## Decision
1. All our data lives in one root directory, `openvelo/`; everything else is foreign and read-only for us.
2. No formatting, repair, in-place editing, or deletion outside our manifest. Name collisions with foreign paths stop the operation.
3. Writes are create-new plus replace-by-rename through `openvelo/.tmp/`, verified by SHA-256; critical small state uses two slots with sequence numbers; multi-file installs use transaction records under `openvelo/.txn/`. The manifest, not the directory listing, is the source of truth.
4. One writer at a time; the host writes only when the device has unmounted the volume; a set FAT dirty flag blocks writes; no automatic repair.
5. Space is protected: a configurable footprint cap and a minimum free reserve, so the original firmware keeps working.
6. Every write is preceded by a dry-run plan and the preconditions P1-P6; **there is no override**.
7. The proprietary vendor firmware and users' backups are never part of the repository or of release packages; `tools/guard_no_vendor_firmware.py` checks this heuristically in `make check` and on packages.
8. This ADR and the policy authorise **no** device operation.

## Consequences
- Tools and firmware share one rulebook; Desktop can be audited against it.
- FAT metadata cannot be made crash-proof; the design detects (hashes, manifest) rather than pretends.
- The guard is a heuristic net, not proof; human review of release contents remains.
- Whether the original firmware tolerates an unknown root directory is open until gate H1.

## Rejected alternatives
- A dedicated partition on the eMMC: would change the partitioning of a volume we must not modify.
- Writing into the original directories: collides with its own data and updates.
- An "expert override" for preconditions: contradicts the inviolable recovery requirement.
