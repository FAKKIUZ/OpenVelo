# ADR 003: Handling of code derived from c606-oss

Status: accepted (Phase 0)

## Decision
- Files taken from c606-oss are **copied and owned** (no submodule, no subtree), because they must be modified.
- Each copied file keeps its original copyright and licence notice, and gains a line `Origin: HighwayStar/c606-oss @ <commit>`.
- `UPSTREAM.md` lists every imported file, source commit and kind of modification, so that upstream hardware fixes can be ported.
- Full copies of upstream and of the C700-pro-oss fork are **not** committed. `tools/fetch_reference.sh` fetches them at pinned commits into a cache directory outside the repository, for reading only.
- The project is GPL-3.0-or-later.
- Visual design is original. The C700-pro-oss "Daylight" UI is a reference only; none of its code is imported.
- Code from projects without a licence is **never** copied. Ideas and documented hardware facts may be used with credit.
