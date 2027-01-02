# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Which roads lead to which roundabout: poland-latest.osm.pbf + rings-raw.json.gz -> roundabout-ways.bin, so that the car knows
the roundabout ahead from kilometres away. Map data (c) OpenStreetMap contributors, ODbL.
usage: python ways.py poland-latest.osm.pbf rings-raw.json.gz roundabout-ways.bin [YYYYMMDD]     (the same raw file as build.py's)

From every way in, back up the roads: as long as a driver whom navigation tells nothing would come this way. That is the road
going on naturally, and at most ODD junctions where the road taken was not the straightest one; no turn over TURN degrees.
Which of the roads it is, the car decides with the phone's distance to the maneuver.

File, little endian: "NRW1", u32 map date, u32 roundabouts and u32 arms of the base it belongs to, u32 REACH, u32 cells, u32 points,
u32 STEP; the cells: u32 key = floor(lat / CELL_LAT) << 16 | floor(lon / CELL_LON) (16 bits each), u32 first point, sorted by key, and one more
at the end; then the points, 6 bytes: u8 east, u8 north in the cell (256 = across), u8 driving direction (256 = 360 deg,
clockwise from north), u8 distance to the way in: (n + 1/2) * STEP metres for the low 7 bits, the top bit is bit 16 of the
arm's number, u16 the arm's number (of the base's arms)."""
import array, collections, functools, gzip, heapq, json, math, os, struct, sys, time
import numpy as np
import osmium
from build import CAR, IN, LAT_M, PRIVATE, SERVICE, build, closed, direction

REACH, STEP, ODD, TURN = (int(v) for v in os.environ.get("OSM_WAYS", "6000,250,2,55").split(","))
CELL_LAT, CELL_LON = 0.01, 0.015
RANK = {k: i for i, ks in enumerate((("motorway", "trunk"), ("primary", "motorway_link", "trunk_link"), ("secondary", "primary_link"),
        ("tertiary", "secondary_link", "tertiary_link"), ("unclassified", "road"), ("residential",), ("living_street",))) for k in ks}


def turn(a, b):
    return (b - a + 180) % 360 - 180


class Points:
    """Edge -> its points in driving order, rows of (lat, lon), cut out of one long array when asked for."""
    def __init__(self, lat, lon):
        self.lat, self.lon = lat, lon
        self.first, self.last, self.backwards = array.array("i"), array.array("i"), array.array("b")

    def __getitem__(self, e):
        i, j = self.first[e], self.last[e] + 1
        p = np.column_stack((self.lat[i:j], self.lon[i:j]))
        return p[::-1] if self.backwards[e] else p


class Names:
    """Edge -> (name, ref), every pair kept once."""
    def __init__(self):
        self.number, self.all, self.of_edge = {}, [], array.array("i")

    def add(self, name):
        if name not in self.number:
            self.number[name] = len(self.all)
            self.all.append(name)
        return self.number[name]

    def __getitem__(self, e):
        return self.all[self.of_edge[e]]


class ByNode:
    """Node -> its edges, the lowest number first."""
    def __init__(self, nodes, count):
        a = np.frombuffer(nodes, np.int32)
        self.order = np.argsort(a, kind="stable").astype(np.int32)
        self.first = np.searchsorted(a[self.order], np.arange(count + 1)).astype(np.int32)

    def __getitem__(self, n):
        return self.order[self.first[n]:self.first[n + 1]].tolist()


class Lazy:
    """Edge -> a value worked out when asked for."""
    def __init__(self, f):
        self.f = functools.lru_cache(300000)(f)

    def __getitem__(self, e):
        return self.f(e)


class Roads:
    """Directed edges between junctions, in flat arrays: all of Poland as Python objects does not fit in a laptop's memory.
    near: the ways that can arrive at a roundabout."""
    def __init__(self, pbf, near, say):
        names, refs = Names(), array.array("q")
        first, wid, way_dir, rank, way_name, ring = (array.array(c) for c in "qqbbib")
        first.append(0)
        for w in osmium.FileProcessor(pbf, osmium.osm.WAY).with_filter(osmium.filter.KeyFilter("highway")):
            t = w.tags
            if t["highway"] in CAR and t.get("area") != "yes" and not closed(t):
                tags = {k: t[k] for k in ("highway", "oneway", "junction") if k in t}
                refs.extend([n.ref for n in w.nodes])
                first.append(len(refs))
                wid.append(w.id)
                way_dir.append(direction(tags))
                rank.append(RANK[t["highway"]])
                way_name.append(names.add((t.get("name"), t.get("ref"))))
                ring.append(t.get("junction") in ("roundabout", "circular"))
        say("roads:", len(wid))
        refs = np.frombuffer(refs, np.int64)
        ids, times = np.unique(refs, return_counts=True)
        junction = times > 1
        at = np.searchsorted(ids, refs).astype(np.int32)
        del refs, times
        lat, lon = np.zeros(len(ids)), np.full(len(ids), np.nan)
        wanted = osmium.filter.IdFilter(ids.tolist())
        for n in osmium.FileProcessor(pbf, osmium.osm.NODE).with_filter(wanted):
            i = np.searchsorted(ids, n.id)
            lat[i], lon[i] = n.location.lat, n.location.lon
        count = len(ids)
        del wanted, ids
        say("nodes:", count)
        self.k = LAT_M * math.cos(math.radians(52))               # one plane is good enough for turns; lengths have their own
        la, lo, crossing = lat[at], lon[at], junction[at]
        del lat, lon, junction
        metres = np.hypot(np.diff(lo) * LAT_M * np.cos(np.radians(la[:-1])), np.diff(la) * LAT_M)
        unknown = np.isnan(lo)
        self.pts, self.name = Points(la, lo), names
        self.a, self.b, self.length, self.rank, self.ring = (array.array(c) for c in "iidbb")
        self.arriving = {}                                         # (way, index before the last node, last index) -> edge

        def edge(way, i, j, backwards):
            a, b = (j, i) if backwards else (i, j)
            self.a.append(int(at[a]))
            self.b.append(int(at[b]))
            self.length.append(float(metres[i:j].sum()))
            self.rank.append(rank[way])
            self.ring.append(ring[way])
            names.of_edge.append(way_name[way])
            self.pts.first.append(i)
            self.pts.last.append(j)
            self.pts.backwards.append(backwards)
            if wid[way] in near:
                self.arriving[wid[way], (i + 1 if backwards else j - 1) - first[way], b - first[way]] = len(self.a) - 1

        for way in range(len(wid)):
            f, g = first[way], first[way + 1]
            if g - f < 2 or unknown[f:g].any():
                continue
            cut = [f] + (np.flatnonzero(crossing[f + 1:g - 1]) + f + 1).tolist() + [g - 1]
            for i, j in zip(cut, cut[1:]):
                if way_dir[way] >= 0:
                    edge(way, i, j, 0)
                if way_dir[way] <= 0:
                    edge(way, i, j, 1)
        self.out, self.into = ByNode(self.a, count), ByNode(self.b, count)
        self.leaves = Lazy(lambda e: self.bearing(self.pts[e]))
        self.arrives = Lazy(lambda e: (self.bearing(self.pts[e][::-1]) + 180) % 360)
        say("edges:", len(self.a))

    def bearing(self, p):
        """Of the first 18 m."""
        left, (y0, x0) = 18.0, p[0]
        x = y = 0.0
        for q in p[1:]:
            x, y = (q[1] - x0) * self.k, (q[0] - y0) * LAT_M
            if math.hypot(x, y) >= left:
                break
        return math.degrees(math.atan2(x, y)) % 360

    def back(self, e, o):
        """o is e driven the other way."""
        return self.b[o] == self.a[e] and self.a[o] == self.b[e] and abs(self.length[o] - self.length[e]) < 0.5

    def goes_on(self, e):
        """The edge driven after e when nobody says a thing; -1 = none."""
        c = [o for o in self.out[self.b[e]] if not self.back(e, o)]
        if not c:
            return -1
        if len(c) == 1:
            return c[0]
        t = sorted((abs(turn(self.arrives[e], self.leaves[o])), o) for o in c)
        same = [x for x in t if x[0] < 75 and any(a and a == b for a, b in zip(self.name[e], self.name[x[1]]))]
        if len(same) == 1:
            return same[0][1]
        if t[0][0] > 80:
            return -1
        ahead = [x for x in t if x[0] < 60]
        if ahead:
            best = max(min(self.rank[o] for _, o in ahead), self.rank[e])
            return next(o for _, o in ahead if self.rank[o] <= best)
        return t[0][1]


def main():
    t0 = time.time()
    say = lambda *a: print("%5.0f s" % (time.time() - t0), *a, flush=True)
    with gzip.open(sys.argv[2], "rt", encoding="utf-8") as f:
        raw = json.load(f)
    rings, _ = build(raw)
    say("roundabouts:", len(rings))
    m = Roads(sys.argv[1], {w["id"] for w in raw["ways"]}, say)
    entry, arms, missing = {}, 0, 0                                # edge -> number of the arm it arrives by
    for r in rings:
        for a in r[4][:255]:
            if a[1] & IN and not a[1] & (SERVICE | PRIVATE):
                way, i, s = a[5]
                e = m.arriving.get((way, i + s, i))
                if e is None:
                    missing += 1
                else:
                    entry[e] = arms
            arms += 1
    say("ways in:", len(entry), "without a road:", missing)
    natural = {}
    cells, points = collections.defaultdict(list), 0
    for e0, arm in entry.items():
        todo, seen = [(0.0, 0, e0)], {}
        while todo:
            d, odd, e = heapq.heappop(todo)
            if seen.get(e, 99) <= odd:                             # shorter and no odder already
                continue
            seen[e] = odd
            points += sample(m.pts[e], m.length[e], d, arm, cells)
            if d + m.length[e] >= REACH:
                continue
            for p in m.into[m.a[e]]:
                if m.ring[p] or p in entry or m.back(e, p):
                    continue
                if p not in natural:
                    natural[p] = m.goes_on(p)
                if natural[p] == e:
                    heapq.heappush(todo, (d + m.length[e], odd, p))
                elif odd < ODD and abs(turn(m.arrives[p], m.leaves[e])) < TURN:
                    heapq.heappush(todo, (d + m.length[e], odd + 1, p))
    say("points:", points)
    head, body, n = [], [], 0
    for key in sorted(cells):
        head.append(struct.pack("<II", key, n))
        c = sorted(set(cells[key]))
        body.append(b"".join(c))
        n += len(c)
    head.append(struct.pack("<II", 0xffffffff, n))
    date = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    with open(sys.argv[3], "wb") as f:
        f.write(struct.pack("<4sIIIIIII", b"NRW1", date, len(rings), arms, REACH, len(cells), n, STEP) + b"".join(head) + b"".join(body))
    most = max(len(v) for v in cells.values())
    say("cells: %d, most points in one: %d, file: %.1f MB" % (len(cells), most, (32 + 8 * len(head) + 6 * n) / 1e6))


def sample(p, length, to_go, arm, cells):
    """Points where the distance to the way in is STEP / 2, STEP * 3 / 2 ... p is driven towards it, to_go = metres from its end."""
    n, start, s = 0, to_go + length, 0.0
    want = (math.ceil(to_go / STEP - 0.5) + 0.5) * STEP            # the lowest such distance on this edge
    at = []
    while want <= min(start, REACH):
        at.append(start - want)
        want += STEP
    if not at:
        return 0
    at.reverse()
    for (y0, x0), (y1, x1) in zip(p[:-1], p[1:]):
        k = LAT_M * math.cos(math.radians(y0))
        dx, dy = (x1 - x0) * k, (y1 - y0) * LAT_M
        l = math.hypot(dx, dy)
        while n < len(at) and at[n] <= s + l + 1e-6 and l > 0:
            t = min(1.0, max(0.0, (at[n] - s) / l))
            lat, lon = (y0 + (y1 - y0) * t) / CELL_LAT, (x0 + (x1 - x0) * t) / CELL_LON
            cy, cx = math.floor(lat), math.floor(lon)
            far = round((start - at[n]) / STEP - 0.5)
            if not 0 <= far < 128 or not 0 <= arm < 1 << 17:
                raise ValueError("does not fit the file: distance step %d of 127, arm %d of %d" % (far, arm, (1 << 17) - 1))
            cells[(cy & 0xffff) << 16 | cx & 0xffff].append(struct.pack("<BBBBH", int((lon - cx) * 256), int((lat - cy) * 256),
                round(math.degrees(math.atan2(dx, dy)) % 360 / 360 * 256) % 256, far | arm >> 16 << 7, arm & 0xffff))
            n += 1
        s += l
    return n


if __name__ == "__main__":
    main()
