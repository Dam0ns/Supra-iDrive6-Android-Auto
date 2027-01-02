# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Poland's roundabouts out of an OpenStreetMap extract (.osm.pbf) into one small file. (c) OpenStreetMap contributors, ODbL.
usage: python extract.py poland-latest.osm.pbf rings-raw.json.gz
Keeps: ways tagged junction=roundabout / circular, highway=mini_roundabout nodes, every highway that touches them and the
highways those continue into (for the approach), with node ids, positions and the tags that decide who may drive where."""
import gzip, json, sys, time
import osmium

TAGS = ("highway", "junction", "oneway", "access", "vehicle", "motor_vehicle", "motorcar", "name", "ref", "service",
        "lanes", "turn:lanes", "area", "layer", "construction")
WALK = {"footway", "path", "cycleway", "steps", "pedestrian", "bridleway", "corridor", "platform", "proposed", "construction",
        "razed", "abandoned", "elevator", "bus_guideway", "raceway", "rest_area", "services"}


def ways(path):
    p = osmium.FileProcessor(path, osmium.osm.WAY).with_filter(osmium.filter.KeyFilter("highway"))
    for w in p:
        yield w


def main(src, dst):
    t0 = time.time()
    say = lambda *a: print("%5.0f s" % (time.time() - t0), *a, flush=True)
    keep, rings, ring_nodes = {}, set(), set()

    def store(w):
        keep[w.id] = {"id": w.id, "n": [n.ref for n in w.nodes], "t": {k: w.tags[k] for k in TAGS if k in w.tags}}

    minis = {}
    for n in osmium.FileProcessor(src, osmium.osm.NODE).with_filter(osmium.filter.TagFilter(("highway", "mini_roundabout"))):
        minis[n.id] = {"lon": n.location.lon, "lat": n.location.lat, "t": {k: v for k, v in n.tags if k in ("direction", "name")}}
    say("mini roundabouts:", len(minis))
    total = 0
    for w in ways(src):
        total += 1
        if w.tags.get("junction") in ("roundabout", "circular") and w.tags.get("highway") not in WALK:
            store(w)
            rings.add(w.id)
            ring_nodes.update(keep[w.id]["n"])
    say("highways:", total, "roundabout ways:", len(rings))
    want = ring_nodes | set(minis)
    for step in (1, 2):
        ends = set()
        for w in ways(src):
            if w.id in keep or w.tags.get("highway") in WALK or w.tags.get("area") == "yes":
                continue
            if any(n.ref in want for n in w.nodes):
                store(w)
                ends.update((keep[w.id]["n"][0], keep[w.id]["n"][-1]))
        say("pass", step, "ways kept:", len(keep))
        want = ends - ring_nodes
    need = set(n for w in keep.values() for n in w["n"])
    pos = {}
    for n in osmium.FileProcessor(src, osmium.osm.NODE).with_filter(osmium.filter.IdFilter(need)):
        pos[n.id] = (round(n.location.lon, 7), round(n.location.lat, 7))
    say("nodes:", len(pos), "of", len(need))
    if len(pos) < len(need):
        say("WARNING: missing nodes are at the edge of the extract")
    with gzip.open(dst, "wt", encoding="utf-8", compresslevel=6) as f:
        json.dump({"source": "OpenStreetMap contributors, ODbL", "rings": sorted(rings), "minis": minis,
                   "ways": list(keep.values()), "nodes": {str(k): v for k, v in pos.items()}}, f, ensure_ascii=False,
                  separators=(",", ":"))
    say("done:", dst)


main(sys.argv[1], sys.argv[2])
