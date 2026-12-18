#!/usr/bin/env python3
"""Check a configuration tree (the layout of openvelo/) on the PC: schemas plus the rules schemas cannot express.

SPDX-License-Identifier: GPL-3.0-or-later

Read-only: it never writes, and it is not a device tool. Rules: docs/architecture/config-formats.md.

    ovconfig_check.py TREE [--repo DIR]     exit 0 ok, 1 problems found, 2 usage/I-O error
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("ovschema", os.path.join(HERE, "ovschema.py"))
ovschema = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ovschema)

# kind -> directory inside the tree
DIRS = {"profile": "config/profiles", "screen": "config/screens", "widget": "config/widgets",
        "theme": "config/themes", "bike": "bikes"}
# widget type -> (required fields, optional fields, allowed data-source types)
WIDGETS = {
    "number": ({"source"}, {"label"}, {"number"}),
    "text": (set(), {"label", "text", "source"}, {"text", "enum", "bool"}),
    "bar": ({"source", "min", "max"}, {"label"}, {"number"}),
    "graph": ({"source"}, {"label", "min", "max", "window_s"}, {"number"}),
    "icon": ({"icon"}, set(), set()),
    "shape": ({"shape"}, set(), set()),
    "composite": ({"widget"}, set(), set()),
    "climb": (set(), set(), set()),
    "clock": (set(), {"label"}, set()),
    "map": (set(), set(), set()),
}
PLACEMENT = {"id", "type", "x", "y", "w", "h"}
MANIFEST_TOP = {"config", "maps", "routes", "rides", "bikes", "styles", "fonts", "logs"}
RESERVED = {"con", "prn", "aux", "nul"} | {"%s%d" % (p, i) for p in ("com", "lpt") for i in range(1, 10)}


def load_document(path, kind, repo, problems, label):
    """Load strictly and validate against the schema of the file's own major. Return the document or None."""
    try:
        doc = ovschema.load_json(path)
    except (ValueError, OSError, RecursionError) as ex:
        problems.append("%s: not loadable: %s" % (label, ex))
        return None
    schema_dir = os.path.join(repo, "schemas", kind)
    majors = ovschema.schema_majors(schema_dir)
    version = doc.get("version") if isinstance(doc, dict) else None
    if type(version) is not int or version not in majors:
        problems.append("%s: unknown or missing major version" % label)
        return None
    errs = ovschema.validate(ovschema.load_json(os.path.join(schema_dir, majors[version])), doc)
    problems.extend("%s: %s" % (label, e) for e in errs)
    return None if errs else doc


def check_elements(elements, grid, sources, widget_types, limits, label, problems):
    """Placement, overlap and per-type rules of the widgets of a screen or the parts of a composite widget."""
    if grid["columns"] > limits["max_grid_columns"] or grid["rows"] > limits["max_grid_rows"]:
        problems.append("%s: grid larger than %dx%d" % (label, limits["max_grid_columns"], limits["max_grid_rows"]))
        return
    seen, used = set(), set()
    for el in elements:
        who = "%s: '%s'" % (label, el["id"])
        if el["id"] in seen:
            problems.append("%s duplicate id" % who)
        seen.add(el["id"])
        if el["x"] + el["w"] > grid["columns"] or el["y"] + el["h"] > grid["rows"]:
            problems.append("%s outside the grid" % who)
        else:
            cells = {(x, y) for x in range(int(el["x"]), int(el["x"] + el["w"]))
                     for y in range(int(el["y"]), int(el["y"] + el["h"]))}
            if cells & used:
                problems.append("%s overlaps another widget" % who)
            used |= cells
        kind = el["type"]
        if kind != "composite" and kind not in widget_types:
            problems.append("%s type '%s' not offered by caps" % (who, kind))
        required, optional, source_types = WIDGETS[kind]
        fields = set(el) - PLACEMENT
        problems.extend("%s missing '%s'" % (who, f) for f in sorted(required - fields))
        problems.extend("%s field '%s' not used by %s" % (who, f, kind) for f in sorted(fields - required - optional))
        if kind == "text" and ("text" in el) == ("source" in el):
            problems.append("%s needs exactly one of 'text' and 'source'" % who)
        if "min" in el and "max" in el and not el["min"] < el["max"]:
            problems.append("%s min must be below max" % who)
        if "source" in el and source_types:
            src = sources.get(el["source"])
            if src is None:
                problems.append("%s unknown data source '%s'" % (who, el["source"]))
            elif src["type"] not in source_types:
                problems.append("%s cannot show a %s source" % (who, src["type"]))


def check_manifest(doc, problems, label="manifest.json"):
    """The manifest lists only files OpenVelo manages, inside openvelo/ (emmc-file-policy.md)."""
    seen = set()
    for entry in doc["files"]:
        path = entry["path"]
        parts = path.split("/")
        if path != "LAYOUT" and (len(parts) < 2 or parts[0] not in MANIFEST_TOP):
            problems.append("%s: '%s' is not in a directory OpenVelo manages" % (label, path))
        if any(p.split(".")[0].lower() in RESERVED for p in parts):
            problems.append("%s: '%s' uses a reserved name" % (label, path))
        if path.lower().endswith(".old"):
            problems.append("%s: '%s' is a replacement leftover" % (label, path))
        if path.lower() in seen:
            problems.append("%s: '%s' listed twice (names are case-insensitive)" % (label, path))
        seen.add(path.lower())


def check_tree(tree, repo):
    """Return a list of problem strings (empty if the configuration is consistent)."""
    problems = []
    caps = ovschema.load_json(os.path.join(repo, "generated", "caps.json"))
    sources = {s["id"]: s for s in ovschema.load_json(os.path.join(repo, "generated", "datasources.json"))["sources"]}
    limits, widget_types = caps["limits"], set(caps["widgets"]["types"])

    docs = {}
    for kind, sub in DIRS.items():
        docs[kind] = {}
        d = os.path.join(tree, sub)
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else ():
            if not f.endswith(".json"):
                continue
            label = "%s/%s" % (sub, f)
            doc = load_document(os.path.join(d, f), kind, repo, problems, label)
            # A rejected file still counts as present, so one error does not cascade into "missing" errors.
            docs[kind][f[:-5]] = doc
            if doc is not None and f != doc["id"] + ".json":
                problems.append("%s: file name must be '%s.json'" % (label, doc["id"]))
    settings = None
    path = os.path.join(tree, "config", "settings.json")
    if os.path.exists(path):
        settings = load_document(path, "settings", repo, problems, "config/settings.json")
    else:
        problems.append("config/settings.json: missing")
    path = os.path.join(tree, "manifest.json")
    if os.path.exists(path):
        manifest = load_document(path, "manifest", repo, problems, "manifest.json")
        if manifest is not None:
            check_manifest(manifest, problems)

    def need(kind, ident, label):
        if ident not in docs[kind]:
            problems.append("%s: unknown %s '%s'" % (label, kind, ident))

    if settings:
        need("profile", settings["active_profile"], "config/settings.json")
    if len(docs["profile"]) > limits["max_profiles"]:
        problems.append("config/profiles: more than %d profiles" % limits["max_profiles"])

    for name, doc in docs["profile"].items():
        if doc is None:
            continue
        label = "%s/%s.json" % (DIRS["profile"], name)
        if len(doc["screens"]) > limits["max_screens_per_profile"]:
            problems.append("%s: more than %d screens" % (label, limits["max_screens_per_profile"]))
        if len(set(doc["screens"])) != len(doc["screens"]):
            problems.append("%s: a screen is listed twice" % label)
        for screen in doc["screens"]:
            need("screen", screen, label)
        for kind in ("theme", "bike"):
            if kind in doc:
                need(kind, doc[kind], label)
        scores = doc.get("climbs", {}).get("category_scores", [])
        if any(a >= b for a, b in zip(scores, scores[1:])):
            problems.append("%s: climb category scores must increase" % label)
        climbs = doc.get("climbs", {})                  # a missing limit takes the default of climb-detection.md
        if climbs.get("merge_gap_min_m", 200) > climbs.get("merge_gap_max_m", 500):
            problems.append("%s: climb merge_gap_min_m is larger than merge_gap_max_m" % label)
        for alert in doc.get("alerts", ()):
            src = sources.get(alert["source"])
            if src is None or src["type"] != "number":
                problems.append("%s: alert source '%s' is not a known number" % (label, alert["source"]))
            if "above" not in alert and "below" not in alert:
                problems.append("%s: alert on '%s' has no threshold" % (label, alert["source"]))

    for name, doc in docs["widget"].items():
        if doc is not None:
            check_elements(doc["parts"], doc["grid"], sources, widget_types, limits,
                           "%s/%s.json" % (DIRS["widget"], name), problems)

    for name, doc in docs["screen"].items():
        if doc is None:
            continue
        label = "%s/%s.json" % (DIRS["screen"], name)
        check_elements(doc["widgets"], doc["grid"], sources, widget_types, limits, label, problems)
        drawn = 0  # primitives after expanding composite widgets: this is what the device builds
        for el in doc["widgets"]:
            if el["type"] != "composite":
                drawn += 1
            elif "widget" in el:
                need("widget", el["widget"], label)
                drawn += len((docs["widget"].get(el["widget"]) or {}).get("parts", ()))
        if drawn > limits["max_widgets_per_screen"]:
            problems.append("%s: %d widgets after expansion, limit %d" % (label, drawn, limits["max_widgets_per_screen"]))
    return problems


def main(argv):
    repo = os.path.dirname(HERE)
    if len(argv) == 4 and argv[2] == "--repo":
        repo = argv[3]
    elif len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    if not os.path.isdir(argv[1]):
        print("error: not a directory: %s" % argv[1], file=sys.stderr)
        return 2
    try:
        problems = check_tree(argv[1], repo)
    except (ovschema.SchemaError, ValueError, OSError) as ex:
        print("error: %s" % ex, file=sys.stderr)
        return 2
    for p in problems:
        print("FAIL " + p)
    if not problems:
        print("ok: configuration tree %s is consistent" % argv[1])
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
