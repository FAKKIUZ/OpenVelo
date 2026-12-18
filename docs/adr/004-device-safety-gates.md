# ADR 004: Device safety gates

Status: accepted (Phase 0)

The requirement and the gate list are defined in `docs/architecture/device-safety-and-recovery.md`.

## Decision
- Tools are read-only unless a write mode is explicitly requested and a verified backup manifest is supplied.
- Repository CI never accesses hardware.
- Any change to what the installer may write (bootloader, partition table, `otadata`, eFuses, nRF) needs its own ADR and the project lead's approval.
- Release notes state tested vendor firmware and hardware revisions. Unknown revisions are refused by default.
