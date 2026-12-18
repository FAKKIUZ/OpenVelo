#!/usr/bin/env python3
"""openvelo: write catalog.json, the list of downloadable maps the device reads. SPDX-License-Identifier: GPL-3.0-or-later

Usage: python3 -B -I tools/maps/catalog.py <maps-dir> <release-tag> <YYYY-MM-DD>
<maps-dir> mirrors openvelo/maps/ on the device. Writes <maps-dir>/catalog.json; downloads and uploads nothing.
Format: docs/architecture/map-distribution.md
"""
import datetime, hashlib, json, pathlib, re, sys

REPO = "https://github.com/FAKKIUZ/openvelo-maps/releases/download"
# countries small enough (under about 300 MB) to be one map: europe/<id>/<id>.map
COUNTRIES = {
    "albania": "Albania", "andorra": "Andorra", "cyprus": "Cipro", "estonia": "Estonia", "kosovo": "Kosovo",
    "latvia": "Lettonia", "liechtenstein": "Liechtenstein", "malta": "Malta",
    "moldova": "Moldavia", "montenegro": "Montenegro", "north-macedonia": "Macedonia del Nord", "slovenia": "Slovenia",
}
KINDS = ("map", "ovroads", "ovtowns")   # the files of one area, all named after it
REGIONS = {
    "abruzzo": "Abruzzo", "basilicata": "Basilicata", "calabria": "Calabria", "campania": "Campania",
    "emilia-romagna": "Emilia-Romagna", "friuli-venezia-giulia": "Friuli-Venezia Giulia", "lazio": "Lazio",
    "liguria": "Liguria", "lombardia": "Lombardia", "marche": "Marche", "molise": "Molise", "piemonte": "Piemonte",
    "puglia": "Puglia", "sardegna": "Sardegna", "sicilia": "Sicilia", "toscana": "Toscana",
    "trentino-alto-adige": "Trentino-Alto Adige", "umbria": "Umbria", "valle-d-aosta": "Valle d'Aosta", "veneto": "Veneto",
}
SWISS = {"switzerland": "Switzerland"}
# countries published in regions: europe/<country>/<region>/<region>.map
# countries published as one area: europe/<id>/<id>/<id>.map (like Switzerland)
ONE_AREA = {
    "austria": "Austria", "belgium": "Belgio", "czech-republic": "Cechia", "denmark": "Danimarca", "finland": "Finlandia",
    "luxembourg": "Lussemburgo", "netherlands": "Paesi Bassi", "norway": "Norvegia", "portugal": "Portogallo",
    "slovakia": "Slovacchia", "sweden": "Svezia", "turkey": "Turchia", "united-kingdom": "Regno Unito",
}
FRANCE = {
    "alsace": "Alsace", "aquitaine": "Aquitaine", "auvergne": "Auvergne", "basse-normandie": "Basse-Normandie",
    "bourgogne": "Bourgogne", "bretagne": "Bretagne", "centre": "Centre", "champagne-ardenne": "Champagne-Ardenne",
    "corse": "Corse", "franche-comte": "Franche-Comte", "haute-normandie": "Haute-Normandie", "ile-de-france": "Ile-de-France",
    "languedoc-roussillon": "Languedoc-Roussillon", "limousin": "Limousin", "lorraine": "Lorraine",
    "midi-pyrenees": "Midi-Pyrenees", "nord-pas-de-calais": "Nord-Pas-de-Calais", "pays-de-la-loire": "Pays de la Loire",
    "picardie": "Picardie", "poitou-charentes": "Poitou-Charentes",
    "provence-alpes-cote-d-azur": "Provence-Alpes-Cote d'Azur", "rhone-alpes": "Rhone-Alpes",
}
SPAIN = {
    "andalucia": "Andalucia", "aragon": "Aragon", "asturias": "Asturias", "cantabria": "Cantabria",
    "castilla-la-mancha": "Castilla-La Mancha", "castilla-y-leon": "Castilla y Leon", "catalunya": "Catalunya",
    "comunidad-de-madrid": "Comunidad de Madrid", "comunidad-foral-de-navarra": "Navarra",
    "comunitat-valenciana": "Comunitat Valenciana", "euskadi": "Euskadi", "extremadura": "Extremadura", "galicia": "Galicia",
    "illes-balears": "Illes Balears", "la-rioja": "La Rioja", "region-de-murcia": "Region de Murcia",
}
POLAND = {
    "dolnoslaskie": "Dolnoslaskie", "kujawsko-pomorskie": "Kujawsko-Pomorskie", "lodzkie": "Lodzkie", "lubelskie": "Lubelskie",
    "lubuskie": "Lubuskie", "malopolskie": "Malopolskie", "mazowieckie": "Mazowieckie", "opolskie": "Opolskie",
    "podkarpackie": "Podkarpackie", "podlaskie": "Podlaskie", "pomorskie": "Pomorskie", "slaskie": "Slaskie",
    "swietokrzyskie": "Swietokrzyskie", "warminsko-mazurskie": "Warminsko-Mazurskie", "wielkopolskie": "Wielkopolskie",
    "zachodniopomorskie": "Zachodniopomorskie",
}
BY_REGION = {"italy": REGIONS, "switzerland": SWISS, "france": FRANCE, "spain": SPAIN, "poland": POLAND,
             **{c: {c: n} for c, n in ONE_AREA.items()}}


def entry(path):
    if not path.is_file() or path.stat().st_size == 0:
        sys.exit(f"missing or empty: {path}")
    with path.open("rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    return {"name": path.name, "size": path.stat().st_size, "sha256": digest}


def build(root, tag, date):
    if not re.fullmatch(r"[a-z0-9][a-z0-9.-]*", tag):
        sys.exit(f"bad tag: {tag}")
    datetime.date.fromisoformat(date)
    regions = []

    def area(d, name):
        rel = d.relative_to(root).as_posix()
        regions.append({"id": d.name, "name": name, "path": rel,
                        "files": [entry(d / f"{d.name}.{k}") for k in KINDS]})

    europe = root / "europe"
    if not europe.is_dir():
        sys.exit(f"missing folder: {europe}")
    for c in sorted(p for p in europe.iterdir() if p.is_dir()):
        if c.name in COUNTRIES:
            area(c, COUNTRIES[c.name])
        elif c.name in BY_REGION:
            for d in sorted(p for p in c.iterdir() if p.is_dir()):
                if d.name not in BY_REGION[c.name]:
                    sys.exit(f"unknown region folder: {d.name}")
                area(d, BY_REGION[c.name][d.name])
        else:
            sys.exit(f"unknown country folder: {c.name}")
    if not regions:
        sys.exit("no region folders")
    return {"version": 1, "date": date, "base": f"{REPO}/{tag}/",
            "regions": regions}


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    root = pathlib.Path(sys.argv[1])
    text = json.dumps(build(root, sys.argv[2], sys.argv[3]), indent=1) + "\n"
    tmp = root / "catalog.json.part"
    tmp.write_text(text, encoding="utf-8")
    tmp.replace(root / "catalog.json")
    print(root / "catalog.json")
