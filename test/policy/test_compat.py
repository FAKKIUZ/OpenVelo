"""Tests of tools/check_compat.py and of the shipped compat/compat.json. SPDX-License-Identifier: GPL-3.0-or-later"""
import copy
import json
import os
import subprocess
import sys
import unittest

from _load import ROOT, load

cc = load("check_compat")
SHA_A, SHA_B = "a" * 64, "b" * 64


def base_doc():
    return {
        "format": "openvelo.compat", "version": 1,
        "policy": {"unknown_combination_install": "refuse", "unknown_combination_readonly": "allow"},
        "boards": [{"board_id": "cc700pro", "display_name": "GEOID CC700 Pro"}],
        "entries": [],
    }


def match(**kw):
    m = {k: None for k in cc.MATCH_KEYS}
    m.update(kw)
    return m


def tested_entry(eid="t1", **kw):
    e = {"id": eid, "board_id": "cc700pro", "state": "tested",
         "match": match(vendor_fw_version=["V1"], vendor_app_sha256=[SHA_A]),
         "nrf_unpinned_reason": "the nRF version cannot be read before install",
         "evidence": [{"kind": "project-test", "ref": "report 1", "date": "2027-01-02", "gate": "H3"}]}
    e.update(kw)
    return e


def untested_entry(eid="u1", **kw):
    e = {"id": eid, "board_id": "cc700pro", "state": "untested", "match": match(vendor_fw_version=["V1"]),
         "evidence": [{"kind": "third-party-report", "ref": "somewhere"}]}
    e.update(kw)
    return e


def identity(**kw):
    i = {"format": "openvelo.device-identity", "version": 1, "board_id": "cc700pro",
         "soc": {"chip": "esp32s3", "revision": "v0.2"}, "flash": {"size_mb": 16, "jedec": "c8/4018"},
         "psram": {"size_mb": 8, "mode": "octal"},
         "vendor_fw": {"version": "V1", "app_sha256": SHA_A}, "partition_table_sha256": None,
         "bootloader_sha256": None, "nrf": {"version": None}}
    i.update(kw)
    return i


def doc_with(*entries):
    d = base_doc()
    d["entries"] = list(entries)
    return d


class ShippedFileTest(unittest.TestCase):
    def test_shipped_compat_is_valid(self):
        with open(os.path.join(ROOT, "compat", "compat.json"), encoding="utf-8") as f:
            self.assertEqual(cc.validate(json.load(f)), [])

    def test_shipped_compat_has_no_tested_entry_yet(self):
        with open(os.path.join(ROOT, "compat", "compat.json"), encoding="utf-8") as f:
            doc = json.load(f)
        self.assertEqual([e["id"] for e in doc["entries"] if e["state"] == "tested"], [])

    def test_example_identity_is_valid_and_not_installable(self):
        with open(os.path.join(ROOT, "compat", "compat.json"), encoding="utf-8") as f:
            doc = json.load(f)
        with open(os.path.join(ROOT, "compat", "examples", "identity-cc700pro-example.json"), encoding="utf-8") as f:
            ident = json.load(f)
        self.assertEqual(cc.validate_identity(ident), [])
        r = cc.decide(doc, ident, True, True, True)          # even with every precondition satisfied
        self.assertFalse(r["install_allowed"])
        self.assertTrue(r["readonly_allowed"])

    def test_cli(self):
        def run(*a):
            return subprocess.run([sys.executable, "-B", "-I", os.path.join(ROOT, "tools", "check_compat.py"), *a],
                                  capture_output=True, text=True)
        c = os.path.join(ROOT, "compat", "compat.json")
        i = os.path.join(ROOT, "compat", "examples", "identity-cc700pro-example.json")
        self.assertEqual(run("validate", c).returncode, 0)
        self.assertEqual(run("decide", c, i, "--backup-verified", "--restore-verified", "--owner-authorised").returncode, 1)
        self.assertEqual(run("decide", c, i, "--nonsense").returncode, 2)
        self.assertEqual(run("validate", os.path.join(ROOT, "compat", "missing.json")).returncode, 2)


class ValidationTest(unittest.TestCase):
    def errors(self, doc):
        return cc.validate(doc)

    def test_minimal_valid(self):
        self.assertEqual(self.errors(doc_with(untested_entry(), tested_entry())), [])

    def test_unknown_policy_values_rejected(self):
        d = base_doc()
        d["policy"]["unknown_combination_install"] = "allow"
        self.assertTrue(self.errors(d))
        d = base_doc()
        d["policy"]["unknown_combination_readonly"] = "refuse"
        self.assertTrue(self.errors(d))

    def test_bad_state_and_unknown_keys(self):
        self.assertTrue(self.errors(doc_with(untested_entry(state="maybe"))))
        self.assertTrue(self.errors(doc_with(untested_entry(extra=1))))
        d = base_doc()
        d["surprise"] = 1
        self.assertTrue(self.errors(d))

    def test_duplicate_ids_and_unknown_board(self):
        self.assertTrue(self.errors(doc_with(untested_entry("x"), untested_entry("x"))))
        self.assertTrue(self.errors(doc_with(untested_entry(board_id="nope"))))

    def test_tested_requires_app_fingerprint(self):
        e = tested_entry(match=match(vendor_fw_version=["V1"]))
        self.assertTrue(any("vendor_app_sha256" in x for x in self.errors(doc_with(e))))

    def test_tested_requires_project_test_with_gate_and_date(self):
        e = tested_entry(evidence=[{"kind": "third-party-report", "ref": "x"}])
        self.assertTrue(any("project-test" in x for x in self.errors(doc_with(e))))
        e = tested_entry(evidence=[{"kind": "project-test", "ref": "x", "gate": "H1", "date": "2027-01-01"}])
        self.assertTrue(self.errors(doc_with(e)))             # H1 is read-only: not a test of a build
        e = tested_entry(evidence=[{"kind": "project-test", "ref": "x", "gate": "H3"}])
        self.assertTrue(self.errors(doc_with(e)))             # no date

    def test_tested_must_pin_nrf_or_explain(self):
        e = tested_entry()
        del e["nrf_unpinned_reason"]
        self.assertTrue(self.errors(doc_with(e)))
        e["match"]["nrf_version"] = ["1.8.17"]
        self.assertEqual(self.errors(doc_with(e)), [])

    def test_refused_requires_reason(self):
        e = untested_entry(state="refused")
        self.assertTrue(self.errors(doc_with(e)))
        e["reason"] = "bricked a unit"
        self.assertEqual(self.errors(doc_with(e)), [])

    def test_bad_hash_and_empty_match_list(self):
        e = tested_entry(match=match(vendor_fw_version=["V1"], vendor_app_sha256=["ABC"]))
        self.assertTrue(self.errors(doc_with(e)))
        self.assertTrue(self.errors(doc_with(untested_entry(match=match(vendor_fw_version=[])))))

    def test_untested_cannot_carry_a_project_test(self):
        e = untested_entry(evidence=[{"kind": "project-test", "ref": "x", "gate": "H3", "date": "2027-01-01"}])
        self.assertTrue(self.errors(doc_with(e)))


class IdentityTest(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(cc.validate_identity(identity()), [])

    def test_personal_or_unit_fields_rejected(self):
        for key in ("mac", "serial", "ssid", "email", "uid"):
            i = identity()
            i["vendor_fw"][key] = "x"
            self.assertTrue(cc.validate_identity(i), key)
        i = identity()
        i["MAC"] = "aa:bb"
        self.assertTrue(cc.validate_identity(i))

    def test_bad_hash(self):
        i = identity(partition_table_sha256="nothex")
        self.assertTrue(cc.validate_identity(i))


class DecisionTest(unittest.TestCase):
    def test_unknown_board(self):
        r = cc.decide(doc_with(tested_entry()), identity(board_id="other"), True, True, True)
        self.assertEqual((r["state"], r["install_allowed"], r["readonly_allowed"]), ("unknown", False, True))

    def test_unknown_combination_refuses_install(self):
        i = identity()
        i["vendor_fw"] = {"version": "V9", "app_sha256": SHA_B}
        r = cc.decide(doc_with(tested_entry(), untested_entry()), i, True, True, True)
        self.assertEqual((r["state"], r["install_allowed"]), ("unknown", False))

    def test_untested_refuses_even_with_all_preconditions(self):
        r = cc.decide(doc_with(untested_entry()), identity(), True, True, True)
        self.assertEqual((r["state"], r["install_allowed"]), ("untested", False))

    def test_tested_needs_all_three_preconditions(self):
        d = doc_with(tested_entry())
        for flags in [(False, True, True), (True, False, True), (True, True, False), (False, False, False)]:
            r = cc.decide(d, identity(), *flags)
            self.assertEqual(r["state"], "tested")
            self.assertFalse(r["install_allowed"], flags)
            self.assertTrue(r["reasons"])
        self.assertTrue(cc.decide(d, identity(), True, True, True)["install_allowed"])

    def test_refused_overrides_tested(self):
        refused = untested_entry("r1", state="refused", reason="known bad",
                                 match=match(vendor_app_sha256=[SHA_A]))
        r = cc.decide(doc_with(tested_entry(), refused), identity(), True, True, True)
        self.assertEqual((r["state"], r["install_allowed"]), ("refused", False))
        self.assertTrue(r["readonly_allowed"])

    def test_more_specific_entry_wins_over_broader_untested(self):
        broad = untested_entry("broad", match=match(soc_revision=["v0.2"]))
        d = doc_with(broad, tested_entry())
        self.assertEqual(cc.decide(d, identity(soc={"revision": "v0.2"}), True, True, True)["state"], "tested")

    def test_equal_specificity_prefers_the_restrictive_state(self):
        a = tested_entry("a", match=match(vendor_app_sha256=[SHA_A]))
        b = untested_entry("b", match=match(vendor_app_sha256=[SHA_A]))
        self.assertEqual(cc.decide(doc_with(a, b), identity(), True, True, True)["state"], "untested")

    def test_unknown_identity_field_cannot_satisfy_a_pinned_field(self):
        e = tested_entry(match=match(vendor_app_sha256=[SHA_A], nrf_version=["1.8.17"]))
        r = cc.decide(doc_with(e), identity(), True, True, True)         # nRF version unknown in the identity
        self.assertEqual((r["state"], r["install_allowed"]), ("unknown", False))

    def test_missing_fingerprint_in_identity_is_not_a_match(self):
        i = identity()
        i["vendor_fw"]["app_sha256"] = None
        r = cc.decide(doc_with(tested_entry()), i, True, True, True)
        self.assertFalse(r["install_allowed"])


if __name__ == "__main__":
    unittest.main()
