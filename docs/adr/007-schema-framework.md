# ADR 007: Schema framework (JSON Schema draft, versioning, validator)

Status: accepted (T1.2, approved by the project lead). The T1.4 addendum below is approved. Specification: [schema-versioning.md](../architecture/schema-versioning.md).

## Context
Every OpenVelo data format (settings, profile, screen, widget, theme, bike, manifests, `caps.json`, `datasources.json`) is declarative JSON that the Desktop writes and the device reads. Formats must evolve without breaking installed devices, and invalid files must be rejected before they reach a device. No validator may be installed without approval.

## Decision
1. **Dialect:** JSON Schema **draft 2020-12** (`$schema` = `https://json-schema.org/draft/2020-12/schema`). Schemas stay inside the subset below, which is also valid for newer tooling.
2. **Versioning:** every format file carries `format` (string id), `version` (integer **major**) and `minor` (integer). Minor changes are additive only; breaking changes bump the major and ship a migration. Details in the specification.
3. **Validator for T1.2:** a small standard-library validator, `tools/ovschema.py`. The approved container image (`espressif/idf:v5.4.2`, Python 3.12) was checked read-only (no network, no mounts) and has **no** `jsonschema` module; the PC has none either. Nothing was installed or downloaded.
4. **The validator is not a complete JSON Schema implementation.** Supported keywords: `type`, `enum`, `const`, `required`, `properties`, `additionalProperties`, `items`, `minItems`, `maxItems`, `minLength`, `maxLength`, `pattern`, `minimum`, `maximum`, local `$ref` (`#/$defs/NAME` only), and annotations (`$schema`, `$id`, `$comment`, `$defs`, `title`, `description`, `default`, `examples`).
5. **Fail closed:** a schema using any other keyword (`oneOf`, `anyOf`, `allOf`, `not`, `if`, `patternProperties`, `uniqueItems`, `format`, `exclusiveMinimum`, `multipleOf`, remote `$ref`, ...) is refused with an error, never silently under-checked.
6. **Strict loading:** instances are rejected if they have duplicate keys, `NaN`/`Infinity`, a UTF-8 BOM or invalid UTF-8.
7. **Corpus rule:** each schema directory has, for every major N, `examples/vN/valid/`, `examples/vN/invalid/` (well-formed JSON that must fail validation) and `examples/vN/malformed/` (must fail to load). `make policy` runs the corpus check; a valid example that fails, or an invalid one that passes, fails the build.

## Known limits (stated, not hidden)
- Python `re` is not ECMA-262; patterns in schemas are limited to a simple common subset (character classes, anchors, quantifiers) and must be checked again if the device ever validates.
- No `format` checking (dates, URIs); formats needing it use `pattern`.
- No cross-field rules (`oneOf`, `if/then`, `dependentRequired`). Such rules are checked by dedicated code with tests (as `check_compat.py` does) or force a validator upgrade.
- The validator checks instances; it does not check that a schema is a *meaningful* schema beyond the subset rules.
- Verified only against our own tests, not against the official JSON Schema test suite.

## Alternatives
- **`jsonschema` (Python, MIT):** complete and widely used; not available here and needs approval to install. Remains the upgrade path: because schemas stay in the subset, it can read them (regex results may differ, see the T1.4 addendum). Decision point: T1.4, when the real schemas show whether the subset is enough.
- **Hand-written checks per format** (as in `check_compat.py`): no shared rules, no machine-readable schema for the Desktop. Rejected as the general approach.

## Addendum (T1.4)
- **Validator decision:** keep `tools/ovschema.py`; no new dependency. Per-type widget rules and cross-file rules live in `tools/ovconfig_check.py`.
- `pattern` is matched with `re.fullmatch` (a deviation from JSON Schema's unanchored search): `$` no longer accepts a trailing newline. The validator does not require anchors; official schemas must have them (project test). This replaces the earlier statement that the schemas validate unchanged with other tools: regex results can differ between engines ([schema-versioning.md](../architecture/schema-versioning.md), section 4).
- Numbers that overflow a double (`1e400`, or an equally large integer) are rejected at load time.
- The corpus is per major (`examples/v<N>/`) and every major is checked.

## Consequences
- No new dependency, no licence entry beyond project code.
- The device does **not** run a validator (no scripting, small firmware); it parses defensively. Schemas are for the PC side and for tests.
- Authorises no device operation.
