#!/usr/bin/env python3
"""Create an offline C710 map pack from OpenStreetMap's public Overpass API.

Usage: python c710_map_pack.py [--output c710_brasov.c7m]
No third-party packages are needed. This fetches OSM vector data, not map tiles.
See OFFLINE_MAP_README.md for attribution, coverage, and copy instructions.
"""
import argparse
import struct
import sys
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET

# Initial Brașov-area coverage. Widening this area can make packs too large for
# the C710's RAM, so this first version deliberately keeps a local city extent.
SOUTH, WEST, NORTH, EAST = 45.55, 25.42, 45.75, 25.78
OVERPASS_URLS = [
    "https://overpass-api.de" + "/api/interpreter",
    "https://kumi.systems" + "/api/interpreter",
]
MAX_FEATURES = 16000
MAX_POINTS = 160000

def osm_query():
    box = "%.5f,%.5f,%.5f,%.5f" % (SOUTH, WEST, NORTH, EAST)
    return ("[out:xml][timeout:60];(way[highway](" + box + ");"
            "way[railway](" + box + ");way[waterway](" + box + ");"
            "way[landuse](" + box + ");way[natural](" + box + ");"
            "way[building][name](" + box + ");node[place](" + box + ");"
            "node[amenity](" + box + ");node[railway=station](" + box + "););"
            "(._;>;);out body;")


def feature_type(tags):
    if tags.get("place") or tags.get("amenity") or tags.get("railway") == "station":
        return 7
    highway = tags.get("highway", "")
    if highway in ("motorway", "trunk", "primary", "secondary", "tertiary", "motorway_link", "trunk_link", "primary_link"):
        return 1
    if highway:
        return 2
    if tags.get("railway"):
        return 3
    if tags.get("waterway") or tags.get("natural") in ("water", "wetland"):
        return 4
    if tags.get("landuse") in ("forest", "grass", "meadow", "park", "recreation_ground") or tags.get("leisure") == "park":
        return 5
    bldg = tags.get("building", "")
    if bldg and (tags.get("name") or bldg in ("cathedral", "church", "hospital", "train_station", "civic", "public", "university", "mall", "stadium")):
        return 6
    return 0


def ascii_label(s):
    return (s or "").encode("ascii", "ignore")[:47]


def main():
    ap = argparse.ArgumentParser(description="Build an offline OpenStreetMap map pack for the Mio C710")
    ap.add_argument("--output", default="c710_brasov.c7m", help="output map file (default c710_brasov.c7m)")
    args = ap.parse_args()
        payload = urllib.parse.urlencode({"data": osm_query()}).encode("ascii")
    root = None
    for api_url in OVERPASS_URLS:
        print("Downloading Brașov-area OpenStreetMap vector data from %s ..." % api_url)
        req = urllib.request.Request(api_url, data=payload, headers={"User-Agent": "C710OfflineAtlas/1.0 (personal offline map pack)"})
        try:
            with urllib.request.urlopen(req, timeout=90) as response:
                root = ET.fromstring(response.read())
                break
        except Exception as exc:
            print("Mirror failed (%s), trying next..." % exc)
    if root is None:
        sys.exit("Map data download failed on all mirrors. Try again in a minute.")

    nodes = {}
    ways = []
    for el in root:
        if el.tag == "node":
            nodes[el.attrib.get("id")] = (float(el.attrib["lat"]), float(el.attrib["lon"]))
        elif el.tag == "way":
            tags = {t.attrib.get("k", ""): t.attrib.get("v", "") for t in el.findall("tag")}
            typ = feature_type(tags)
            if typ:
                ways.append((typ, ascii_label(tags.get("name")), [n.attrib.get("ref") for n in el.findall("nd")]))

    features = []
    point_total = 0
    # Higher-value map layers are retained first if a future data refresh exceeds device limits.
    ways.sort(key=lambda w: (w[0], not bool(w[1])), reverse=False)
    for typ, name, refs in ways:
        coords = [nodes[r] for r in refs if r in nodes and SOUTH <= nodes[r][0] <= NORTH and WEST <= nodes[r][1] <= EAST]
        if len(coords) >= 2 and point_total + len(coords) <= MAX_POINTS:
            features.append((typ, name, coords)); point_total += len(coords)
        if len(features) >= MAX_FEATURES:
            break
    # Named OSM nodes (places, amenities, stations) become map markers.
    for el in root.findall("node"):
        tags = {t.attrib.get("k", ""): t.attrib.get("v", "") for t in el.findall("tag")}
        typ = feature_type(tags)
        if typ != 7:
            continue
        lat, lon = float(el.attrib["lat"]), float(el.attrib["lon"])
        if SOUTH <= lat <= NORTH and WEST <= lon <= EAST:
            features.append((7, ascii_label(tags.get("name") or tags.get("amenity") or tags.get("place")), [(lat, lon)]))
            if len(features) >= MAX_FEATURES:
                break

    if not features:
        sys.exit("The extract contained no supported features; no map was written.")
    with open(args.output, "wb") as out:
        out.write(b"C7MP")
        out.write(struct.pack("<BiiiiI", 1, round(SOUTH * 1e7), round(WEST * 1e7), round(NORTH * 1e7), round(EAST * 1e7), len(features)))
        for typ, name, coords in features:
            out.write(struct.pack("<BHB", typ, len(coords), len(name)))
            out.write(name)
            for lat, lon in coords:
                x = max(0, min(65535, round((lon - WEST) / (EAST - WEST) * 65535)))
                y = max(0, min(65535, round((NORTH - lat) / (NORTH - SOUTH) * 65535)))
                out.write(struct.pack("<HH", x, y))
    print("Created %s: %d features, %d coordinates, %d bytes" % (args.output, len(features), point_total, __import__("os").path.getsize(args.output)))
    print("Data © OpenStreetMap contributors, ODbL 1.0")


if __name__ == "__main__":
    main()
