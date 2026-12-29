# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Which roads lead to which roundabout: poland-latest.osm.pbf + rings-raw.json.gz -> roundabout-ways.bin, so that the car knows
the roundabout ahead from kilometres away. Map data (c) OpenStreetMap contributors, ODbL.
usage: python ways.py poland-latest.osm.pbf rings-raw.json.gz roundabout-ways.bin [YYYYMMDD]     (the same raw file as build.py's)

From every way in, back up the roads: as long as a driver whom navigation tells nothing would come this way. That is the road
going on naturally, and at most ODD junctions where the road taken was not the straightest one; no turn over TURN degrees.
Which of the roads it is, the car decides with the phone's distance to the maneuver.

File, little endian: "NRW1", u32 map date, u32 roundabouts and u32 arms of the base it belongs to, u32 REACH, u32 cells, u32 points,
u32 STEP; the cells: u32 key = floor(lat / CELL_LAT) << 16 | floor(lon / CELL_LON), u32 first point, sorted by key, and one more
at the end; then the points, 6 bytes: u8 east, u8 north in the cell (256 = across), u8 driving direction (256 = 360 deg,
clockwise from north), u8 distance to the way in: (n + 1/2) * STEP metres for the low 7 bits, the top bit is bit 16 of the
arm's number, u16 the arm's number (of the base's arms)."""
import collections, gzip, heapq, json, math, os, struct, sys, time
import numpy as np
import osmium
from build import CAR, IN, LAT_M, PRIVATE, SERVICE, build, closed, direction

REACH, STEP, ODD, TURN = (int(v) for v in os.environ.get("OSM_WAYS", "6000,250,2,55").split(","))
CELL_LAT, CELL_LON = 0.01, 0.015
RANK = {k: i for i, ks in enumerate((("motorway", "trunk"), ("primary", "motorway_link", "trunk_link"), ("secondary", "primary_link"),
        ("tertiary", "secondary_link", "tertiary_link"), ("unclassified", "road"), ("residential",), ("living_street",))) for k in ks}


def turn(a, b):
    return (b - a + 180) % 360 - 180


class Roads:
    """Directed edges between junctions."""
    def __init__(self, pbf, say):
        ways = []
        for w in osmium.FileProcessor(pbf, osmium.osm.WAY).with_filter(osmium.filter.KeyFilter("highway")):
            t = w.tags
            if t["highway"] in CAR and t.get("area") != "yes" and not closed(t):
                tags = {k: t[k] for k in ("highway", "oneway", "junction") if k in t}
                ways.append((w.id, np.array([n.ref for n in w.nodes], np.int64), direction(tags), RANK[t["highway"]], t.get("name"),
                             t.get("ref"), t.get("junction") in ("roundabout", "circular")))
        say("roads:", len(ways))
        refs = np.concatenate([w[1] for w in ways])
        ids, times = np.unique(refs, return_counts=True)
        junction = times > 1
        lat, lon = np.zeros(len(ids)), np.full(len(ids), np.nan)
        for n in osmium.FileProcessor(pbf, osmium.osm.NODE).with_filter(osmium.filter.IdFilter(ids.tolist())):
            i = np.searchsorted(ids, n.id)
            lat[i], lon[i] = n.location.lat, n.location.lon
        say("nodes:", len(ids))
        self.k = LAT_M * math.cos(math.radians(52))               # one plane is good enough for turns; lengths have their own
        self.a, self.b, self.length, self.rank, self.name, self.pts, self.ring = [], [], [], [], [], [], []
        self.arriving = {}                                         # (way, index before the last node, last index) -> edge
        for wid, r, d, rank, name, ref, ring in ways:
            at = np.searchsorted(ids, r)
            if np.isnan(lon[at]).any() or len(r) < 2:
                continue
            cut = [0] + [i for i in range(1, len(r) - 1) if junction[at[i]]] + [len(r) - 1]
            la, lo = lat[at], lon[at]
            for i, j in zip(cut, cut[1:]):
                p = np.column_stack((la[i:j + 1], lo[i:j + 1]))
                dy, dx = np.diff(p[:, 0]) * LAT_M, np.diff(p[:, 1]) * LAT_M * np.cos(np.radians(p[:-1, 0]))
                l = float(np.hypot(dx, dy).sum())
                if d >= 0:
                    self.add(at[i], at[j], l, rank, (name, ref), p, ring)
                    self.arriving[wid, j - 1, j] = len(self.a) - 1
                if d <= 0:
                    self.add(at[j], at[i], l, rank, (name, ref), p[::-1], ring)
                    self.arriving[wid, i + 1, i] = len(self.a) - 1
        self.out, self.into = collections.defaultdict(list), collections.defaultdict(list)
        for e in range(len(self.a)):
            self.out[self.a[e]].append(e)
            self.into[self.b[e]].append(e)
        self.leaves = [self.bearing(p) for p in self.pts]
        self.arrives = [(self.bearing(p[::-1]) + 180) % 360 for p in self.pts]
        say("edges:", len(self.a))

    def add(self, a, b, l, rank, name, p, ring):
        self.a.append(int(a)); self.b.append(int(b)); self.length.append(l); self.rank.append(rank)
        self.name.append(name); self.pts.append(p); self.ring.append(ring)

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
        rings, _ = build(json.load(f))
    say("roundabouts:", len(rings))
    m = Roads(sys.argv[1], say)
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
            cells[cy << 16 | cx].append(struct.pack("<BBBBH", int((lon - cx) * 256), int((lat - cy) * 256),
                round(math.degrees(math.atan2(dx, dy)) % 360 / 360 * 256) % 256, round((start - at[n]) / STEP - 0.5) | arm >> 16 << 7, arm & 0xffff))
            n += 1
        s += l
    return n


if __name__ == "__main__":
    main()
