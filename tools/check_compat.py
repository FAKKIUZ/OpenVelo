#!/usr/bin/env python3
"""Validate compat.json and a device identity, and compute the install decision (reference implementation).

SPDX-License-Identifier: GPL-3.0-or-later

This is the reference for the logic a future installer must implement (docs/architecture/multi-revision-compatibility.md,
ADR 006). Standard library only. It never talks to a device: an identity is a JSON file produced elsewhere.

    check_compat.py validate COMPAT_JSON
    check_compat.py decide COMPAT_JSON IDENTITY_JSON [--backup-verified] [--restore-verified] [--owner-authorised]

Exit status: 0 ok, 1 validation failure (decide: install not allowed), 2 usage or I/O error.
"""
import json
import re
import sys

COMPAT_FORMAT, IDENTITY_FORMAT = "openvelo.compat", "openvelo.device-identity"
STATES = ("tested", "untested", "refused")
MATCH_KEYS = ("soc_revision", "flash_jedec", "psram_mb", "vendor_fw_version", "vendor_app_sha256",
              "partition_table_sha256", "bootloader_sha256", "nrf_version")
SHA_KEYS = ("vendor_app_sha256", "partition_table_sha256", "bootloader_sha256")
HARDWARE_GATES = ("H2", "H3", "H4")
ID_RE = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
SHA_RE = re.compile(r"^[0-9a-f]{64}$")
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
# Identity must never carry anything that identifies a person or a single unit.
FORBIDDEN_KEYS = {"mac", "mac_address", "serial", "serial_number", "uid", "unique_id", "chip_id", "ssid", "password",
                  "psk", "email", "user", "username", "name_of_owner", "token", "efuse", "efuse_blocks", "ip"}


def _strict(obj, allowed, path, errors, required=()):
    if not isinstance(obj, dict):
        errors.append("%s: must be an object" % path)
        return False
    for k in obj:
        if k not in allowed:
            errors.append("%s: unknown key '%s'" % (path, k))
    for k in required:
        if k not in obj:
            errors.append("%s: missing key '%s'" % (path, k))
    return True


def validate(doc):
    """Return a list of error strings (empty if the compat document is valid)."""
    e = []
    if not _strict(doc, {"format", "version", "policy", "boards", "entries", "notes"}, "$", e,
                   ("format", "version", "policy", "boards", "entries")):
        return e
    if doc.get("format") != COMPAT_FORMAT:
        e.append("$.format: must be '%s'" % COMPAT_FORMAT)
    if doc.get("version") != 1:
        e.append("$.version: unsupported (expected 1)")
    pol = doc.get("policy")
    if _strict(pol, {"unknown_combination_install", "unknown_combination_readonly"}, "$.policy", e,
               ("unknown_combination_install", "unknown_combination_readonly")):
        if pol.get("unknown_combination_install") != "refuse":
            e.append("$.policy.unknown_combination_install: must be 'refuse'")
        if pol.get("unknown_combination_readonly") != "allow":
            e.append("$.policy.unknown_combination_readonly: must be 'allow'")
    boards = doc.get("boards")
    board_ids = set()
    if not isinstance(boards, list) or not boards:
        e.append("$.boards: must be a non-empty list")
        boards = []
    for i, b in enumerate(boards):
        p = "$.boards[%d]" % i
        if _strict(b, {"board_id", "display_name", "notes"}, p, e, ("board_id", "display_name")):
            bid = b.get("board_id")
            if not isinstance(bid, str) or not ID_RE.match(bid):
                e.append("%s.board_id: invalid" % p)
            elif bid in board_ids:
                e.append("%s.board_id: duplicate '%s'" % (p, bid))
            else:
                board_ids.add(bid)
    entries = doc.get("entries")
    if not isinstance(entries, list):
        e.append("$.entries: must be a list")
        entries = []
    seen = set()
    for i, en in enumerate(entries):
        p = "$.entries[%d]" % i
        if not _strict(en, {"id", "board_id", "state", "match", "evidence", "reason", "nrf_unpinned_reason", "notes"},
                       p, e, ("id", "board_id", "state", "match", "evidence")):
            continue
        eid = en.get("id")
        if not isinstance(eid, str) or not ID_RE.match(eid):
            e.append("%s.id: invalid" % p)
        elif eid in seen:
            e.append("%s.id: duplicate '%s'" % (p, eid))
        else:
            seen.add(eid)
        if en.get("board_id") not in board_ids:
            e.append("%s.board_id: unknown board '%s'" % (p, en.get("board_id")))
        state = en.get("state")
        if state not in STATES:
            e.append("%s.state: must be one of %s" % (p, ", ".join(STATES)))
        match = en.get("match")
        if _strict(match, set(MATCH_KEYS), p + ".match", e):
            for k, v in match.items():
                if v is None:
                    continue
                if not isinstance(v, list) or not v or any(isinstance(x, (dict, list)) or x is None for x in v):
                    e.append("%s.match.%s: must be null or a non-empty list of values" % (p, k))
                elif k in SHA_KEYS and any(not isinstance(x, str) or not SHA_RE.match(x) for x in v):
                    e.append("%s.match.%s: values must be lowercase sha256 hex" % (p, k))
        ev = en.get("evidence")
        project_tests = 0
        if not isinstance(ev, list):
            e.append("%s.evidence: must be a list" % p)
            ev = []
        for j, item in enumerate(ev):
            q = "%s.evidence[%d]" % (p, j)
            if not _strict(item, {"kind", "ref", "date", "gate", "note"}, q, e, ("kind", "ref")):
                continue
            if item.get("kind") not in ("project-test", "third-party-report"):
                e.append("%s.kind: must be 'project-test' or 'third-party-report'" % q)
            if "date" in item and not (isinstance(item["date"], str) and DATE_RE.match(item["date"])):
                e.append("%s.date: must be YYYY-MM-DD" % q)
            if item.get("kind") == "project-test":
                if item.get("gate") not in HARDWARE_GATES or "date" not in item:
                    e.append("%s: a project-test needs a hardware gate (%s) and a date" % (q, "/".join(HARDWARE_GATES)))
                else:
                    project_tests += 1
        if state == "tested":
            m = match if isinstance(match, dict) else {}
            if not m.get("vendor_app_sha256"):
                e.append("%s: a 'tested' entry must pin match.vendor_app_sha256 (a version string is not enough)" % p)
            if not project_tests:
                e.append("%s: a 'tested' entry needs at least one 'project-test' evidence item" % p)
            if not m.get("nrf_version") and not en.get("nrf_unpinned_reason"):
                e.append("%s: a 'tested' entry must pin match.nrf_version or give nrf_unpinned_reason" % p)
        if state == "refused" and not en.get("reason"):
            e.append("%s.reason: required for a 'refused' entry" % p)
        if state != "tested" and project_tests and state == "untested":
            e.append("%s: 'untested' entry carries a project-test; promote it or remove the test" % p)
    return e


def validate_identity(ident):
    e = []
    allowed = {"format", "version", "board_id", "soc", "flash", "psram", "vendor_fw", "partition_table_sha256",
               "bootloader_sha256", "nrf", "sources"}
    if not _strict(ident, allowed, "$", e, ("format", "version", "board_id")):
        return e
    if ident.get("format") != IDENTITY_FORMAT:
        e.append("$.format: must be '%s'" % IDENTITY_FORMAT)
    if ident.get("version") != 1:
        e.append("$.version: unsupported (expected 1)")
    if not isinstance(ident.get("board_id"), str) or not ID_RE.match(ident["board_id"]):
        e.append("$.board_id: invalid")

    def walk(o, path):
        if isinstance(o, dict):
            for k, v in o.items():
                if k.lower() in FORBIDDEN_KEYS:
                    e.append("%s.%s: personal or unit-identifying field is not allowed in an identity" % (path, k))
                walk(v, "%s.%s" % (path, k))
        elif isinstance(o, list):
            for i, v in enumerate(o):
                walk(v, "%s[%d]" % (path, i))
    walk(ident, "$")
    for key in ("partition_table_sha256", "bootloader_sha256"):
        v = ident.get(key)
        if v is not None and not (isinstance(v, str) and SHA_RE.match(v)):
            e.append("$.%s: must be null or lowercase sha256 hex" % key)
    vf = ident.get("vendor_fw")
    if isinstance(vf, dict):
        v = vf.get("app_sha256")
        if v is not None and not (isinstance(v, str) and SHA_RE.match(v)):
            e.append("$.vendor_fw.app_sha256: must be null or lowercase sha256 hex")
    return e


def _get(d, *path):
    for k in path:
        if not isinstance(d, dict):
            return None
        d = d.get(k)
    return d


def identity_values(ident):
    return {
        "soc_revision": _get(ident, "soc", "revision"),
        "flash_jedec": _get(ident, "flash", "jedec"),
        "psram_mb": _get(ident, "psram", "size_mb"),
        "vendor_fw_version": _get(ident, "vendor_fw", "version"),
        "vendor_app_sha256": _get(ident, "vendor_fw", "app_sha256"),
        "partition_table_sha256": ident.get("partition_table_sha256"),
        "bootloader_sha256": ident.get("bootloader_sha256"),
        "nrf_version": _get(ident, "nrf", "version"),
    }


def entry_matches(entry, values):
    """All pinned fields must be present in the identity and equal one of the listed values.
    A field that is unknown (None) in the identity can never satisfy a pinned field."""
    for k, wanted in entry["match"].items():
        if wanted is None:
            continue
        have = values.get(k)
        if have is None or have not in wanted:
            return False
    return True


def decide(doc, ident, backup_verified=False, restore_verified=False, owner_authorised=False):
    """Reference decision. Read-only diagnostics are always allowed; install only for a 'tested' match
    with all three safety preconditions satisfied."""
    values = identity_values(ident)
    matched = [en for en in doc["entries"] if en["board_id"] == ident.get("board_id") and entry_matches(en, values)]
    reasons = []
    if not any(b["board_id"] == ident.get("board_id") for b in doc["boards"]):
        state = "unknown"
        reasons.append("board_id '%s' is not in the compatibility matrix" % ident.get("board_id"))
    elif not matched:
        state = "unknown"
        reasons.append("no matrix entry matches this hardware/firmware combination")
    else:
        refused = [en for en in matched if en["state"] == "refused"]
        if refused:
            state = "refused"
            reasons += ["refused by '%s': %s" % (en["id"], en.get("reason", "")) for en in refused]
        else:
            top = max(sum(1 for v in en["match"].values() if v is not None) for en in matched)
            best = [en for en in matched if sum(1 for v in en["match"].values() if v is not None) == top]
            state = "untested" if any(en["state"] == "untested" for en in best) else "tested"
            if state == "untested":
                reasons.append("combination is not tested by this project")
    if state == "tested":
        for flag, text in ((backup_verified, "no verified complete backup"),
                           (restore_verified, "restore procedure not verified"),
                           (owner_authorised, "no explicit authorisation from the device owner")):
            if not flag:
                reasons.append(text)
    install = state == "tested" and backup_verified and restore_verified and owner_authorised
    return {"state": state, "matched_entries": [en["id"] for en in matched], "readonly_allowed": True,
            "install_allowed": install, "reasons": reasons}


def _load(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def main(argv):
    if len(argv) >= 2 and argv[0] == "validate" and len(argv) == 2:
        try:
            errs = validate(_load(argv[1]))
        except (OSError, ValueError) as ex:
            print("check_compat: %s" % ex, file=sys.stderr)
            return 2
        for x in errs:
            print("error:", x)
        print("compat: %s" % ("%d error(s)" % len(errs) if errs else "valid"))
        return 1 if errs else 0
    if len(argv) >= 3 and argv[0] == "decide":
        flags = set(argv[3:])
        if not flags <= {"--backup-verified", "--restore-verified", "--owner-authorised"}:
            print(__doc__, file=sys.stderr)
            return 2
        try:
            doc, ident = _load(argv[1]), _load(argv[2])
        except (OSError, ValueError) as ex:
            print("check_compat: %s" % ex, file=sys.stderr)
            return 2
        errs = validate(doc) + validate_identity(ident)
        if errs:
            for x in errs:
                print("error:", x)
            return 1
        res = decide(doc, ident, "--backup-verified" in flags, "--restore-verified" in flags,
                     "--owner-authorised" in flags)
        print(json.dumps(res, indent=2))
        return 0 if res["install_allowed"] else 1
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
