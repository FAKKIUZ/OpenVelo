# Schema framework and format versioning

Decision record: [ADR 007](../adr/007-schema-framework.md). Applies to every OpenVelo data format. **Specification only: it authorises no device operation.**

## 1. Layout
```
schemas/<name>/<name>.v<MAJOR>.schema.json     one file per major version, kept forever
schemas/<name>/examples/v<MAJOR>/valid/*.json      must validate against that major
schemas/<name>/examples/v<MAJOR>/invalid/*.json    well-formed, must be rejected by it
schemas/<name>/examples/v<MAJOR>/malformed/*.json  must fail to load (syntax, duplicate key, NaN, overflow, BOM)
```
Every schema file in the repository is a supported major: the corpus check requires and checks the three folders for **each** of them, not only the newest.

`schemas/trivial/` is the framework self-test only; it is not a product format. `$id` is `https://openvelo.invalid/schemas/<name>/v<MAJOR>` (a non-resolving placeholder: schemas are never fetched from the network).

## 2. Identity fields in every format file
| Field | Type | Meaning |
|---|---|---|
| `format` | string | format id, `openvelo.<name>` (constant per schema) |
| `version` | integer | **major**; selects the schema file |
| `minor` | integer >= 0 | additive revision within the major |

## 3. Compatibility rules
**Before the first release**, incompatible changes to a schema are allowed in place, provided they are reviewed and documented. **From the first release on**, the major/minor rules below apply.

- **Minor (additive):** new optional fields, new enum values only where readers are documented to ignore unknown values, relaxed limits. A file with `minor` N must stay valid for every reader of the same major that knows minor <= N, **ignoring** fields it does not know. Never rename, remove, retype or tighten.
- **Major (breaking):** anything else. A new `<name>.v<M+1>.schema.json` is added, the old one is **kept**, and a migration from M to M+1 is specified and tested ([config-formats.md](config-formats.md), section 6).
- **Reader on the device:** accepts its supported majors; for a larger major or unknown `format` it refuses the file with a diagnostic and keeps the last good configuration. It ignores unknown fields of a known major (forward compatibility of minors).
- **Writer / Desktop:** validates with the strict schema (`additionalProperties: false` where the format is closed) before writing, so typos are caught on the PC. The strict schema describes the newest minor; the device's tolerance of unknown fields is what makes older firmware accept newer minors.
- A schema file is **immutable once released** except for additive minor changes; every change updates the examples and the corpus.
- Capabilities (`caps.json`) list for each format the `defined_majors` (specified) and the `supported_majors` (handled by the firmware); the Desktop refuses to write a major that is not supported.

## 4. Validator
`tools/ovschema.py` (standard library, subset of draft 2020-12; limits in ADR 007).
```
python3 -B -I tools/ovschema.py validate SCHEMA.json INSTANCE.json    # exit 0 valid, 1 invalid, 2 error
python3 -B -I tools/ovschema.py corpus schemas                        # also run by `make policy`
```
Schemas must stay inside the supported keywords; the validator refuses anything else. 
**`pattern`.** `ovschema.py` matches it against the **whole** string, a deliberate deviation from JSON Schema, where it is an unanchored search. Official OpenVelo schemas must write `^...$` without a top-level `|` (checked by `test_schemas.py`). The anchors reduce the differences between tools but **do not guarantee** the same result:
- Python `re.search` (used by `jsonschema`) lets `$` match before a final newline, so it accepts `"abc\n"` for `^[a-z]+$`; `ovschema.py` rejects it (tested).
- ECMA-262 without the multiline flag is specified to reject it; **not tested here** (no ECMAScript engine used).
- Other constructs (for example `\d`, `\w` on non-ASCII text) also differ between engines.

Any other tool that validates OpenVelo files has to be tested against the example corpus before it is relied on.

## 5. Tests (T1.2)
`test/policy/test_schemas.py`: acceptance (valid example passes, broken one rejected), each supported keyword, boolean-vs-integer handling, fail-closed on unsupported keywords and bad `$ref`, strict loading, and the corpus checker itself against planted bad corpora.

## 6. Open points
- Subset kept after T1.4: the rules the schemas cannot express need project code even with a full validator (cross-file references, data sources, limits). Revisit if a format needs `oneOf`/`if`.
