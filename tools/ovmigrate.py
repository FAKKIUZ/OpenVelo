#!/usr/bin/env python3
"""Migration of OpenVelo format documents from one major version to a newer one.

SPDX-License-Identifier: GPL-3.0-or-later

Library only, in memory: it reads schemas and never writes files. Writing a migrated file follows
docs/architecture/emmc-file-policy.md and is not implemented. STEPS is empty because every product format is still
at major 1. Rules: docs/architecture/config-formats.md.
"""
import copy
import importlib.util
import os

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("ovschema", os.path.join(HERE, "ovschema.py"))
ovschema = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ovschema)

# {(format, from_major): function(document) -> document at from_major + 1}
STEPS = {}


class MigrationError(Exception):
    pass


def _check(doc, name, major, schemas_dir):
    d = os.path.join(schemas_dir, name)
    majors = ovschema.schema_majors(d) if os.path.isdir(d) else {}
    if major not in majors:
        raise MigrationError("openvelo.%s has no major %s" % (name, major))
    errs = ovschema.validate(ovschema.load_json(os.path.join(d, majors[major])), doc)
    if errs:
        raise MigrationError("not a valid openvelo.%s v%d: %s" % (name, major, "; ".join(errs)))


def migrate(document, to_major, schemas_dir, steps=None):
    """Return a new document at to_major. The input is not modified. Each intermediate result is validated."""
    steps = STEPS if steps is None else steps
    fmt = document.get("format") if isinstance(document, dict) else None
    if not isinstance(fmt, str) or not fmt.startswith("openvelo."):
        raise MigrationError("not an OpenVelo format document")
    name, major = fmt[len("openvelo."):], document.get("version")
    if type(major) is not int or type(to_major) is not int:
        raise MigrationError("major versions must be integers")
    if to_major < major:
        raise MigrationError("downgrade from %d to %d is not supported" % (major, to_major))
    doc = copy.deepcopy(document)
    _check(doc, name, major, schemas_dir)
    while major < to_major:
        step = steps.get((fmt, major))
        if step is None:
            raise MigrationError("no migration step for %s from major %d" % (fmt, major))
        doc = step(doc)
        major += 1
        if doc.get("format") != fmt or doc.get("version") != major:
            raise MigrationError("migration step produced the wrong format or version")
        _check(doc, name, major, schemas_dir)
    return doc
