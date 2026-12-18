"""Tests for the schema framework (tools/ovschema.py, ADR 007). SPDX-License-Identifier: GPL-3.0-or-later"""
import json
import os
import re
import shutil
import tempfile
import unittest

from _load import ROOT, load

ov = load("ovschema")
SCHEMAS = os.path.join(ROOT, "schemas")
TRIVIAL = ov.load_json(os.path.join(SCHEMAS, "trivial", "trivial.v1.schema.json"))
GOOD = {"format": "openvelo.trivial", "version": 1, "minor": 0, "label": "demo"}


class Acceptance(unittest.TestCase):
    """T1.2 acceptance: trivial schema + example validate, broken example rejected."""

    def test_valid_example_passes(self):
        self.assertEqual(ov.validate(TRIVIAL, GOOD), [])

    def test_broken_example_rejected(self):
        bad = dict(GOOD, label=7)
        self.assertTrue(ov.validate(TRIVIAL, bad))

    def test_repository_corpus(self):
        problems, n = ov.check_corpus(SCHEMAS)
        self.assertEqual(problems, [])
        self.assertGreaterEqual(n, 10)


class Keywords(unittest.TestCase):
    def v(self, schema, inst):
        return ov.validate(schema, inst)

    def test_type_and_bool_is_not_number(self):
        self.assertTrue(self.v({"type": "integer"}, True))
        self.assertTrue(self.v({"type": "number"}, False))
        self.assertTrue(self.v({"type": "integer"}, 1.5))
        self.assertFalse(self.v({"type": "integer"}, 2.0))
        self.assertFalse(self.v({"type": ["string", "null"]}, None))

    def test_const_enum_distinguish_bool_and_int(self):
        self.assertTrue(self.v({"const": 1}, True))
        self.assertTrue(self.v({"enum": [0, 1]}, False))
        self.assertFalse(self.v({"const": 1}, 1.0))

    def test_required_properties_additional(self):
        s = {"type": "object", "required": ["a"], "properties": {"a": {"type": "string"}},
             "additionalProperties": False}
        self.assertFalse(self.v(s, {"a": "x"}))
        self.assertTrue(self.v(s, {}))
        self.assertTrue(self.v(s, {"a": "x", "b": 1}))
        s2 = {"additionalProperties": {"type": "integer"}}
        self.assertFalse(self.v(s2, {"k": 1}))
        self.assertTrue(self.v(s2, {"k": "x"}))

    def test_items_and_bounds(self):
        s = {"type": "array", "items": {"type": "integer", "minimum": 0, "maximum": 5}, "minItems": 1, "maxItems": 2}
        self.assertFalse(self.v(s, [1, 2]))
        self.assertTrue(self.v(s, []))
        self.assertTrue(self.v(s, [1, 2, 3]))
        self.assertTrue(self.v(s, [6]))
        self.assertTrue(self.v(s, [-1]))

    def test_string_constraints(self):
        s = {"type": "string", "minLength": 2, "maxLength": 3, "pattern": "^[a-z]+$"}
        self.assertFalse(self.v(s, "ab"))
        self.assertTrue(self.v(s, "a"))
        self.assertTrue(self.v(s, "abcd"))
        self.assertTrue(self.v(s, "AB"))

    def test_ref_to_defs(self):
        s = {"$defs": {"x": {"type": "integer"}}, "properties": {"p": {"$ref": "#/$defs/x"}}}
        self.assertFalse(self.v(s, {"p": 1}))
        self.assertTrue(self.v(s, {"p": "1"}))

    def test_boolean_schemas(self):
        self.assertFalse(self.v(True, 1))
        self.assertTrue(self.v(False, 1))


class FailClosed(unittest.TestCase):
    """A schema outside the supported subset is refused, never silently under-checked."""

    def test_unsupported_keywords_rejected(self):
        for kw in ("oneOf", "anyOf", "allOf", "not", "if", "patternProperties", "uniqueItems", "format",
                   "multipleOf", "exclusiveMinimum", "dependentRequired", "minProperties", "contains"):
            with self.assertRaises(ov.SchemaError, msg=kw):
                ov.validate({kw: 1}, 1)

    def test_unsupported_keyword_nested(self):
        with self.assertRaises(ov.SchemaError):
            ov.validate({"properties": {"a": {"oneOf": []}}}, {"a": 1})

    def test_bad_refs(self):
        for ref in ("other.json#/x", "#/properties/a", "http://x/y", "#/$defs/missing"):
            with self.assertRaises(ov.SchemaError, msg=ref):
                ov.validate({"$ref": ref}, 1)

    def test_wrong_draft_and_bad_pattern(self):
        with self.assertRaises(ov.SchemaError):
            ov.validate({"$schema": "http://json-schema.org/draft-07/schema#"}, 1)
        with self.assertRaises(ov.SchemaError):
            ov.validate({"pattern": "("}, "x")

    def test_recursive_ref_bounded(self):
        s = {"$defs": {"a": {"$ref": "#/$defs/a"}}, "$ref": "#/$defs/a"}
        with self.assertRaises(ov.SchemaError):
            ov.validate(s, 1)


class StrictLoad(unittest.TestCase):
    def load_text(self, text):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "x.json")
            with open(p, "wb") as f:
                f.write(text)
            return ov.load_json(p)

    def test_rejects_duplicates_nan_bom_truncation(self):
        for raw in (b'{"a":1,"a":2}', b'{"a":NaN}', b'{"a":Infinity}', b'\xef\xbb\xbf{"a":1}', b'{"a":', b'\xff'):
            with self.assertRaises(ValueError, msg=raw):
                self.load_text(raw)

    def test_accepts_plain(self):
        self.assertEqual(self.load_text(b'{"a":[1,2.5,null]}'), {"a": [1, 2.5, None]})


class Regressions(StrictLoad):
    """T1.4: whole-string patterns, overflowing numbers."""

    def test_pattern_rejects_trailing_newline(self):
        s = {"type": "string", "pattern": "^[a-z]+$"}
        self.assertEqual(ov.validate(s, "abc"), [])
        for bad in ("abc\n", "\nabc", "abc\r\n"):
            self.assertTrue(ov.validate(s, bad), repr(bad))

    def test_unanchored_pattern_still_covers_the_whole_string(self):
        s = {"type": "string", "pattern": "[a-z]+"}
        self.assertEqual(ov.validate(s, "abc"), [])
        for bad in ("123abc", "abc1", "abc\n"):
            self.assertTrue(ov.validate(s, bad), repr(bad))

    def test_unanchored_search_would_accept_a_trailing_newline(self):
        """The difference we rely on: other tools that use re.search are NOT protected by ^...$."""
        self.assertIsNotNone(re.search("^[a-z]+$", "abc\n"))
        self.assertIsNone(re.fullmatch("^[a-z]+$", "abc\n"))

    def test_rejects_numbers_that_become_infinite(self):
        for raw in (b'{"a":1e400}', b'{"a":-1e400}', b'[1.5E+999]', b'1' + b'0' * 400):
            with self.assertRaises(ValueError, msg=raw[:20]):
                self.load_text(raw)
        self.assertEqual(self.load_text(b'[1e308,10]'), [1e308, 10])


def anchored(p):
    """True if p is ^...$ with no top-level "|": then unanchored search and whole-string match agree
    (except for what the engine's "$" does before a final newline)."""
    if not (p.startswith("^") and p.endswith("$")):
        return False
    depth, in_class, i = 0, False, 0
    while i < len(p):
        c = p[i]
        if c == "\\":
            if i == len(p) - 2:
                return False  # the final "$" is escaped
            i += 2
            continue
        if in_class:
            in_class = c != "]"
        elif c == "[":
            in_class = True
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "|" and depth == 0:
            return False
        i += 1
    return True


def patterns(schema):
    """Every "pattern" keyword of a schema (a property that is merely called "pattern" is not one)."""
    if not isinstance(schema, dict):
        return
    if "pattern" in schema:
        yield schema["pattern"]
    for key in ("properties", "$defs"):
        for sub_schema in schema.get(key, {}).values():
            yield from patterns(sub_schema)
    for key in ("items", "additionalProperties"):
        yield from patterns(schema.get(key))


class OfficialPatterns(unittest.TestCase):
    """Project rule (not a validator rule): official schemas write ^...$."""

    def test_official_schemas_are_anchored(self):
        n = 0
        for name in sorted(os.listdir(SCHEMAS)):
            d = os.path.join(SCHEMAS, name)
            for f in ov.schema_majors(d).values():
                for p in patterns(ov.load_json(os.path.join(d, f))):
                    n += 1
                    self.assertTrue(anchored(p), "%s: %s" % (f, p))
        self.assertGreater(n, 10)

    def test_the_rule_itself(self):
        for p in ("[a-z]+", "^[a-z]+", "[a-z]+$", "^a|b$", "^a\\$"):
            self.assertFalse(anchored(p), p)
        for p in ("^(a|b)$", "^[|]$", "^a\\|b$", "^a\\\\$"):
            self.assertTrue(anchored(p), p)
        nested = {"properties": {"pattern": {"items": {"pattern": "x"}}}, "$defs": {"d": {"pattern": "y"}}}
        self.assertEqual(sorted(patterns(nested)), ["x", "y"])


class CorpusChecker(unittest.TestCase):
    """The corpus checker itself must catch a bad corpus (planted failures)."""

    def make(self, mutate):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        shutil.copytree(os.path.join(SCHEMAS, "trivial"), os.path.join(d, "trivial"))
        mutate(os.path.join(d, "trivial", "examples", "v1"))
        return ov.check_corpus(d)[0]

    def put(self, ex, kind, name, text):
        with open(os.path.join(ex, kind, name), "w") as f:
            f.write(text)

    def test_clean_copy_passes(self):
        self.assertEqual(self.make(lambda ex: None), [])

    def test_valid_example_that_fails_is_reported(self):
        self.assertTrue(self.make(lambda ex: self.put(ex, "valid", "bad.json", '{"format":"x"}')))

    def test_invalid_example_that_passes_is_reported(self):
        good = json.dumps(GOOD)
        self.assertTrue(self.make(lambda ex: self.put(ex, "invalid", "oops.json", good)))

    def test_malformed_example_that_loads_is_reported(self):
        self.assertTrue(self.make(lambda ex: self.put(ex, "malformed", "oops.json", "{}")))

    def test_unparseable_in_valid_dir_is_reported(self):
        self.assertTrue(self.make(lambda ex: self.put(ex, "valid", "oops.json", "{")))

    def add_v2(self, ex, with_examples):
        root = os.path.dirname(os.path.dirname(ex))
        s = ov.load_json(os.path.join(root, "trivial.v1.schema.json"))
        s["properties"]["version"] = {"const": 2}
        with open(os.path.join(root, "trivial.v2.schema.json"), "w") as f:
            json.dump(s, f)
        if with_examples:
            shutil.copytree(ex, os.path.join(root, "examples", "v2"))
            p = os.path.join(root, "examples", "v2", "invalid", "unknown-major.json")
            doc = ov.load_json(p)
            doc["version"] = 9  # 2 is a known major here
            with open(p, "w") as out:
                json.dump(doc, out)
            for f in os.listdir(os.path.join(root, "examples", "v2", "valid")):
                p = os.path.join(root, "examples", "v2", "valid", f)
                doc = ov.load_json(p)
                doc["version"] = 2
                with open(p, "w") as out:
                    json.dump(doc, out)

    def test_every_major_needs_a_corpus(self):
        self.assertTrue(self.make(lambda ex: self.add_v2(ex, False)))
        self.assertEqual(self.make(lambda ex: self.add_v2(ex, True)), [])

    def test_old_major_still_checked(self):
        def mut(ex):
            self.add_v2(ex, True)
            self.put(ex, "valid", "bad.json", '{"format":"x"}')
        self.assertTrue(any("examples/v1/" in p for p in self.make(mut)))

    def test_empty_dir_is_reported(self):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d, True)
        self.assertTrue(ov.check_corpus(d)[0])

    def test_unsupported_keyword_in_schema_is_reported(self):
        def mut(ex):
            p = os.path.join(os.path.dirname(os.path.dirname(ex)), "trivial.v1.schema.json")
            s = ov.load_json(p)
            s["oneOf"] = []
            with open(p, "w") as f:
                json.dump(s, f)
        self.assertTrue(self.make(mut))


if __name__ == "__main__":
    unittest.main()
