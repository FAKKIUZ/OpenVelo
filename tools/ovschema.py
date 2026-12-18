#!/usr/bin/env python3
"""Minimal JSON Schema subset validator (standard library only). NOT a complete JSON Schema implementation.

SPDX-License-Identifier: GPL-3.0-or-later

Purpose: validate OpenVelo format files against the schemas in schemas/ without any third-party dependency
(ADR 007). It implements only the keywords listed in SUPPORTED. A schema that uses any other validating keyword is
REJECTED (fail closed), so a schema can never be silently under-checked. Known limits (see ADR 007):
no remote or relative $ref (only "#/$defs/NAME"), no format checking, no oneOf/anyOf/allOf/not/if/then, no
patternProperties, no uniqueItems, no multipleOf, no $dynamicRef, no unevaluated*. Regex uses Python `re`, which is
not identical to ECMA-262. DEVIATION: "pattern" is matched against the WHOLE string (re.fullmatch), while JSON Schema
defines it as an unanchored search. This validator is therefore stricter for unanchored patterns, and a trailing
newline is never accepted by "$". Our own schemas write ^...$ (enforced by test/policy/test_schemas.py).

    ovschema.py validate SCHEMA.json INSTANCE.json     exit 0 valid, 1 invalid, 2 usage/I-O error
    ovschema.py corpus SCHEMAS_DIR                     check schemas/*/examples/vN/{valid,invalid,malformed}/*.json for EVERY major N
"""
import json
import math
import os
import re
import sys

DRAFT = "https://json-schema.org/draft/2020-12/schema"
MAX_DEPTH = 64
# Annotation keywords: carried by schemas but with no validation effect.
ANNOTATIONS = {"$schema", "$id", "$comment", "$defs", "title", "description", "default", "examples"}
SUPPORTED = ANNOTATIONS | {"type", "enum", "const", "required", "properties", "additionalProperties", "items",
                           "minItems", "maxItems", "minLength", "maxLength", "pattern", "minimum", "maximum",
                           "$ref"}
TYPES = ("object", "array", "string", "integer", "number", "boolean", "null")


class SchemaError(Exception):
    """The schema itself is unusable (unsupported keyword, bad $ref, ...)."""


def _no_dups(pairs):
    d = {}
    for k, v in pairs:
        if k in d:
            raise ValueError("duplicate key '%s'" % k)
        d[k] = v
    return d


def _bad_const(name):
    raise ValueError("non-finite number '%s' is not allowed" % name)


def _finite_float(text):
    v = float(text)
    if math.isinf(v):
        raise ValueError("number out of range (would parse as infinity): %.40s" % text)
    return v


def _finite_int(text):
    _finite_float(text)  # an integer too large for a double is infinity for a C reader
    return int(text)


def load_json(path):
    """Strict load: rejects duplicate keys, NaN/Infinity, numbers that overflow a double and a UTF-8 BOM."""
    with open(path, "rb") as f:
        raw = f.read()
    return json.loads(raw.decode("utf-8"), object_pairs_hook=_no_dups, parse_constant=_bad_const,
                      parse_float=_finite_float, parse_int=_finite_int)


def _is_type(v, t):
    if t == "object":
        return isinstance(v, dict)
    if t == "array":
        return isinstance(v, list)
    if t == "string":
        return isinstance(v, str)
    if t == "boolean":
        return isinstance(v, bool)
    if t == "null":
        return v is None
    if t == "integer":
        return (isinstance(v, int) and not isinstance(v, bool)) or (isinstance(v, float) and v.is_integer())
    if t == "number":
        return isinstance(v, (int, float)) and not isinstance(v, bool)
    raise SchemaError("unknown type '%s'" % t)


def _eq(a, b):
    """JSON equality: True != 1, 1 == 1.0."""
    if isinstance(a, bool) or isinstance(b, bool):
        return isinstance(a, bool) and isinstance(b, bool) and a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)):
        return a == b
    if isinstance(a, dict) and isinstance(b, dict):
        return a.keys() == b.keys() and all(_eq(a[k], b[k]) for k in a)
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(_eq(x, y) for x, y in zip(a, b))
    return type(a) is type(b) and a == b


def check_schema(schema, path="#"):
    """Raise SchemaError if the schema uses anything outside the supported subset."""
    if isinstance(schema, bool):
        return
    if not isinstance(schema, dict):
        raise SchemaError("%s: schema must be an object or boolean" % path)
    for k in schema:
        if k not in SUPPORTED:
            raise SchemaError("%s: unsupported keyword '%s'" % (path, k))
    if "$schema" in schema and schema["$schema"] != DRAFT:
        raise SchemaError("%s: $schema must be %s" % (path, DRAFT))
    t = schema.get("type")
    for x in ([t] if isinstance(t, str) else t if isinstance(t, list) else []):
        if x not in TYPES:
            raise SchemaError("%s: unknown type '%s'" % (path, x))
    if "type" in schema and not isinstance(t, (str, list)):
        raise SchemaError("%s: type must be a string or list" % path)
    for key in ("enum", "required"):
        if key in schema and not isinstance(schema[key], list):
            raise SchemaError("%s: %s must be an array" % (path, key))
    if "required" in schema and not all(isinstance(x, str) for x in schema["required"]):
        raise SchemaError("%s: required must list strings" % path)
    for key in ("minItems", "maxItems", "minLength", "maxLength"):
        if key in schema and (not isinstance(schema[key], int) or isinstance(schema[key], bool) or schema[key] < 0):
            raise SchemaError("%s: %s must be a non-negative integer" % (path, key))
    for key in ("minimum", "maximum"):
        if key in schema and (not isinstance(schema[key], (int, float)) or isinstance(schema[key], bool)):
            raise SchemaError("%s: %s must be a number" % (path, key))
    if "pattern" in schema:
        try:
            re.compile(schema["pattern"])
        except (re.error, TypeError) as ex:
            raise SchemaError("%s: bad pattern (%s)" % (path, ex))
    if "properties" in schema:
        if not isinstance(schema["properties"], dict):
            raise SchemaError("%s: properties must be an object" % path)
        for k, s in schema["properties"].items():
            check_schema(s, "%s/properties/%s" % (path, k))
    if "$defs" in schema:
        if not isinstance(schema["$defs"], dict):
            raise SchemaError("%s: $defs must be an object" % path)
        for k, s in schema["$defs"].items():
            check_schema(s, "%s/$defs/%s" % (path, k))
    for key in ("additionalProperties", "items"):
        if key in schema:
            check_schema(schema[key], "%s/%s" % (path, key))
    if "$ref" in schema and not (isinstance(schema["$ref"], str) and schema["$ref"].startswith("#/$defs/")):
        raise SchemaError("%s: only local '#/$defs/NAME' references are supported" % path)


def _resolve(root, ref):
    name = ref[len("#/$defs/"):]
    defs = root.get("$defs", {}) if isinstance(root, dict) else {}
    if name not in defs:
        raise SchemaError("unresolved reference '%s'" % ref)
    return defs[name]


def _validate(root, schema, inst, path, errs, depth):
    if depth > MAX_DEPTH:
        raise SchemaError("schema or instance nesting deeper than %d" % MAX_DEPTH)
    if schema is True:
        return
    if schema is False:
        errs.append("%s: no value is allowed here" % path)
        return
    if "$ref" in schema:
        _validate(root, _resolve(root, schema["$ref"]), inst, path, errs, depth + 1)
    if "type" in schema:
        ts = schema["type"] if isinstance(schema["type"], list) else [schema["type"]]
        if not any(_is_type(inst, t) for t in ts):
            errs.append("%s: expected type %s" % (path, "/".join(ts)))
            return
    if "const" in schema and not _eq(inst, schema["const"]):
        errs.append("%s: must equal %s" % (path, json.dumps(schema["const"])))
    if "enum" in schema and not any(_eq(inst, x) for x in schema["enum"]):
        errs.append("%s: must be one of %s" % (path, json.dumps(schema["enum"])))
    if isinstance(inst, str):
        if "minLength" in schema and len(inst) < schema["minLength"]:
            errs.append("%s: shorter than %d" % (path, schema["minLength"]))
        if "maxLength" in schema and len(inst) > schema["maxLength"]:
            errs.append("%s: longer than %d" % (path, schema["maxLength"]))
        if "pattern" in schema and not re.fullmatch(schema["pattern"], inst):
            errs.append("%s: does not match pattern %s" % (path, schema["pattern"]))
    if isinstance(inst, (int, float)) and not isinstance(inst, bool):
        if "minimum" in schema and inst < schema["minimum"]:
            errs.append("%s: below minimum %s" % (path, schema["minimum"]))
        if "maximum" in schema and inst > schema["maximum"]:
            errs.append("%s: above maximum %s" % (path, schema["maximum"]))
    if isinstance(inst, list):
        if "minItems" in schema and len(inst) < schema["minItems"]:
            errs.append("%s: fewer than %d items" % (path, schema["minItems"]))
        if "maxItems" in schema and len(inst) > schema["maxItems"]:
            errs.append("%s: more than %d items" % (path, schema["maxItems"]))
        if "items" in schema:
            for i, x in enumerate(inst):
                _validate(root, schema["items"], x, "%s[%d]" % (path, i), errs, depth + 1)
    if isinstance(inst, dict):
        for k in schema.get("required", ()):
            if k not in inst:
                errs.append("%s: missing required key '%s'" % (path, k))
        props = schema.get("properties", {})
        for k, v in inst.items():
            if k in props:
                _validate(root, props[k], v, "%s.%s" % (path, k), errs, depth + 1)
            elif "additionalProperties" in schema:
                _validate(root, schema["additionalProperties"], v, "%s.%s" % (path, k), errs, depth + 1)


def validate(schema, instance):
    """Return a list of error strings (empty if valid). Raises SchemaError for an unusable schema."""
    check_schema(schema)
    errs = []
    _validate(schema, schema, instance, "$", errs, 0)
    return errs


def schema_majors(schema_dir):
    """{major: file name} for every NAME.vN.schema.json in a schema directory."""
    name = os.path.basename(os.path.normpath(schema_dir))
    out = {}
    for f in os.listdir(schema_dir):
        m = re.fullmatch(re.escape(name) + r"\.v([1-9][0-9]*)\.schema\.json", f)
        if m:
            out[int(m.group(1))] = f
    return out


def check_corpus(schemas_dir):
    """Every schema file kept in the repository is a supported major: each one must be usable and have its own
    examples/vN corpus (valid ones pass, invalid ones fail, malformed ones do not load).
    Return (list of problems, number of examples checked)."""
    problems, n = [], 0
    found = False
    for name in sorted(os.listdir(schemas_dir)):
        d = os.path.join(schemas_dir, name)
        if not os.path.isdir(d):
            continue
        majors = schema_majors(d)
        for f in sorted(os.listdir(d)):
            if f.endswith(".schema.json") and f not in majors.values():
                problems.append("%s/%s: name is not %s.vN.schema.json" % (name, f, name))
        ex_root = os.path.join(d, "examples")
        for sub in sorted(os.listdir(ex_root)) if os.path.isdir(ex_root) else ():
            if sub not in {"v%d" % m for m in majors}:
                problems.append("%s: examples/%s has no matching schema major" % (name, sub))
        for major in sorted(majors):
            found = True
            try:
                schema = load_json(os.path.join(d, majors[major]))
                check_schema(schema)
            except (SchemaError, ValueError, OSError) as ex:
                problems.append("%s/%s: unusable schema: %s" % (name, majors[major], ex))
                continue
            for kind, want_valid in (("valid", True), ("invalid", False), ("malformed", False)):
                rel = "examples/v%d/%s" % (major, kind)
                ed = os.path.join(d, rel)
                if not os.path.isdir(ed):
                    problems.append("%s: missing %s" % (name, rel))
                    continue
                files = sorted(f for f in os.listdir(ed) if f.endswith(".json"))
                if not files:
                    problems.append("%s: %s is empty" % (name, rel))
                for f in files:
                    n += 1
                    label = "%s/%s/%s" % (name, rel, f)
                    try:
                        errs = validate(schema, load_json(os.path.join(ed, f)))
                    except ValueError as ex:
                        # "malformed" examples must fail to load; the others must load.
                        if kind != "malformed":
                            problems.append("%s: not loadable (%s); only malformed may be" % (label, ex))
                        continue
                    except SchemaError as ex:
                        problems.append("%s: unusable schema: %s" % (label, ex))
                        continue
                    if kind == "malformed":
                        problems.append("%s: should fail to load but loaded" % label)
                    elif want_valid and errs:
                        problems.append("%s: should validate but was rejected: %s" % (label, "; ".join(errs)))
                    elif not want_valid and not errs:
                        problems.append("%s: should be rejected but validated" % label)
    if not found:
        problems.append("no schema found in %s" % schemas_dir)
    return problems, n


def main(argv):
    try:
        if len(argv) == 4 and argv[1] == "validate":
            errs = validate(load_json(argv[2]), load_json(argv[3]))
            for e in errs:
                print("INVALID " + e)
            if not errs:
                print("ok: %s validates against %s (subset validator, see ADR 007)" % (argv[3], argv[2]))
            return 1 if errs else 0
        if len(argv) == 3 and argv[1] == "corpus":
            problems, n = check_corpus(argv[2])
            for p in problems:
                print("FAIL " + p)
            if not problems:
                print("ok: %d schema examples behave as expected (subset validator, see ADR 007)" % n)
            return 1 if problems else 0
    except (SchemaError, ValueError, OSError) as ex:
        print("error: %s" % ex, file=sys.stderr)
        return 2
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
