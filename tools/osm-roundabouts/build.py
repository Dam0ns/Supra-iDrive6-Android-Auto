# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""rings-raw.json.gz (extract.py) -> roundabouts.bin, the small file for the car. Map data (c) OpenStreetMap contributors, ODbL.
usage: python build.py rings-raw.json.gz roundabouts.bin [YYYYMMDD]

File, little endian: "NRB1", u32 map date, u32 roundabouts, u32 arms, then the roundabouts sorted by latitude, then the arms.
Roundabout, 16 bytes: i32 lat 1e-6, i32 lon 1e-6, u32 first arm, u16 ring length in dm, u8 arms, u8 flags (1 clockwise, 2 mini).
Arm, 8 bytes, in driving order round the ring: u16 place on the ring (65536 = once round), u8 flags (1 in, 2 out, 4 service
road or track, 8 closed to the public), u8 bearing from the centre (256 = 360 deg, clockwise from north), then the road's
points NEAR and FAR metres before the ring: i8 east, i8 north of the centre, in 2 m."""
import collections, gzip, json, math, struct, sys

NEAR, FAR = 25.0, 80.0
CAR = {"motorway", "trunk", "primary", "secondary", "tertiary", "unclassified", "residential", "living_street", "road",
       "motorway_link", "trunk_link", "primary_link", "secondary_link", "tertiary_link"}
MINOR = {"service", "track"}
CLOSED = {"no", "private", "agricultural", "forestry", "delivery", "emergency", "military", "bus", "psv"}
IN, OUT, SERVICE, PRIVATE = 1, 2, 4, 8
CLOCKWISE, MINI = 1, 2
LAT_M = 111195.0


def closed(t):
    for k in ("motorcar", "motor_vehicle", "vehicle", "access"):   # the most specific tag decides
        if k in t:
            return t[k] in CLOSED
    return False


def direction(t):
    """1 = only as drawn, -1 = only against, 0 = both."""
    o = t.get("oneway")
    if o == "-1":
        return -1
    if o in ("yes", "true", "1") or (o is None and (t.get("junction") == "roundabout" or t["highway"] == "motorway")):
        return 1
    return 0


class Map:
    def __init__(self, raw):
        self.pos = {int(k): v for k, v in raw["nodes"].items()}
        self.ways = {w["id"]: w for w in raw["ways"]}
        self.rings = set(raw["rings"])
        self.minis = {int(k): v for k, v in raw["minis"].items()}
        self.at = collections.defaultdict(list)    # node -> [(way, index)], ring ways left out
        for w in raw["ways"]:
            if w["id"] in self.rings or (w["t"]["highway"] not in CAR and w["t"]["highway"] not in MINOR):
                continue
            for i, n in enumerate(w["n"]):
                self.at[n].append((w["id"], i))

    def steps(self, node, out):
        """Roads leaving (out) or, against the traffic, coming into node: (way, index, +-1)."""
        for wid, i in self.at[node]:
            w = self.ways[wid]
            d = direction(w["t"])
            for s in (1, -1):
                if 0 <= i + s < len(w["n"]) and (d == 0 or d == (s if out else -s)):
                    yield wid, i, s


def plane(lon0, lat0):
    k = LAT_M * math.cos(math.radians(lat0))
    return lambda p: ((p[0] - lon0) * k, (p[1] - lat0) * LAT_M)


def ring_cycles(m):
    """Every roundabout as its nodes in driving order. A roundabout can be cut into several ways."""
    nxt = collections.defaultdict(list)
    for wid in m.rings:
        n = m.ways[wid]["n"]
        if direction(m.ways[wid]["t"]) == -1:
            n = n[::-1]
        for a, b in zip(n, n[1:]):
            if a != b and b not in nxt[a]:
                nxt[a].append(b)
    seen, cycles, bad = set(), [], 0
    group = {}
    def find(a):
        while group.setdefault(a, a) != a:
            group[a] = group[group[a]]
            a = group[a]
        return a
    for a, bs in list(nxt.items()):
        for b in bs:
            group[find(a)] = find(b)
    parts = collections.defaultdict(list)
    for a in nxt:
        parts[find(a)].append(a)
    for nodes in parts.values():
        best, left, tries = None, set(nodes), 0
        while left and tries < 40:                 # walk on, at a fork the first way, until a node comes again
            tries += 1
            a = min(left)
            path, where = [], {}
            while a not in where:
                where[a] = len(path)
                path.append(a)
                left.discard(a)
                go = nxt.get(a)
                if not go:
                    break
                a = go[tries % len(go)] if len(go) > 1 else go[0]
            else:
                loop = path[where[a]:]
                if len(loop) >= 3 and (best is None or len(loop) > len(best)):
                    best = loop
        if best:
            cycles.append(best)
        else:
            bad += 1
    return cycles, bad


def walk(m, xy, node, wid, i, s, out, ring, want):
    """The road's points away from the ring, for want metres: along the way, then the straightest one on."""
    pts, length, used = [xy(m.pos[node])], 0.0, {wid}
    while length < want:
        n = m.ways[wid]["n"]
        i += s
        node = n[i]
        p = xy(m.pos[node])
        length += math.dist(pts[-1], p)
        if p != pts[-1]:
            pts.append(p)
        if node in ring:
            break
        if 0 <= i + s < len(n):
            continue
        if len(pts) < 2:
            break
        a = math.atan2(pts[-1][1] - pts[-2][1], pts[-1][0] - pts[-2][0])
        best = None
        for w2, j, t in m.steps(node, out):
            if w2 in used:
                continue
            q = xy(m.pos[m.ways[w2]["n"][j + t]])
            d = abs((math.atan2(q[1] - p[1], q[0] - p[0]) - a + math.pi) % (2 * math.pi) - math.pi)
            if d < math.radians(60) and (best is None or d < best[0]):
                best = (d, w2, j, t)
        if not best:
            break
        _, wid, i, s = best
        used.add(wid)
    return pts


def along(pts, d):
    """The point d metres along pts, straight on past the end."""
    for a, b in zip(pts, pts[1:]):
        l = math.dist(a, b)
        if d <= l or b is pts[-1]:
            return (a[0] + (b[0] - a[0]) * d / l, a[1] + (b[1] - a[1]) * d / l) if l else b
        d -= l
    return pts[0]


def arms_of(m, xy, ring, where, middle):
    arms = []
    for node in ring:
        both = {}
        for out in (False, True):
            for wid, i, s in m.steps(node, out):
                if m.ways[wid]["n"][i + s] in where:       # a short cut through the middle
                    continue
                both.setdefault((wid, i, s), 0)
                both[wid, i, s] |= OUT if out else IN
        for (wid, i, s), f in both.items():
            t = m.ways[wid]["t"]
            pts = walk(m, xy, node, wid, i, s, bool(f & OUT), where, FAR)
            if len(pts) < 2:
                continue
            f |= (SERVICE if t["highway"] in MINOR else 0) | (PRIVATE if closed(t) else 0)
            near, far = along(pts, NEAR), along(pts, FAR)
            arms.append((where[node], f, math.degrees(math.atan2(near[0] - middle[0], near[1] - middle[1])) % 360, near, far, (wid, i, s)))
    return sorted(arms, key=lambda a: a[0])


def build(raw):
    m = Map(raw)
    cycles, bad = ring_cycles(m)
    out, skipped = [], collections.Counter({"no closed ring": bad})
    for ring in cycles:
        lon0, lat0 = m.pos[ring[0]]
        xy = plane(lon0, lat0)
        p = [xy(m.pos[n]) for n in ring]
        q = p[1:] + p[:1]
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, q)) / 2
        length = sum(math.dist(a, b) for a, b in zip(p, q))
        if abs(area) < 5 or length > 6000:
            skipped["too small or too long"] += 1
            continue
        cx = sum((a[0] + b[0]) * (a[0] * b[1] - b[0] * a[1]) for a, b in zip(p, q)) / 6 / area
        cy = sum((a[1] + b[1]) * (a[0] * b[1] - b[0] * a[1]) for a, b in zip(p, q)) / 6 / area
        where, d = {}, 0.0
        for n, a, b in zip(ring, p, q):
            where[n] = d / length
            d += math.dist(a, b)
        arms = arms_of(m, xy, ring, where, (cx, cy))
        arms = [(w, f, brg, (a[0] - cx, a[1] - cy), (b[0] - cx, b[1] - cy), at) for w, f, brg, a, b, at in arms]
        lat = lat0 + cy / LAT_M
        lon = lon0 + cx / (LAT_M * math.cos(math.radians(lat0)))
        out.append((lat, lon, length, CLOCKWISE if area < 0 else 0, arms))
    for n, v in m.minis.items():                    # a painted dot: a node on the crossing of ordinary roads
        if n in m.pos:
            xy = plane(*m.pos[n])
            arms = arms_of(m, xy, [n], {n: 0.0}, (0.0, 0.0))
            cw = v["t"].get("direction") == "clockwise"
            turn = -1 if not cw else 1
            arms = sorted(((turn * a[2]) % 360 / 360, *a[1:]) for a in arms)
            out.append((v["lat"], v["lon"], 0.0, MINI | (CLOCKWISE if cw else 0), arms))
    usable = [r for r in out if any(a[1] & IN for a in r[4]) and any(a[1] & OUT for a in r[4])]
    skipped["no way in or out"] = len(out) - len(usable)
    return sorted(usable, key=lambda r: r[0]), skipped


def write(rings, path, date):
    i8 = lambda v: max(-127, min(127, round(v / 2)))
    heads, arms, n = [], [], 0
    for lat, lon, length, flags, aa in rings:
        aa = aa[:255]
        heads.append(struct.pack("<iiIHBB", round(lat * 1e6), round(lon * 1e6), n, min(65535, round(length * 10)), len(aa), flags))
        n += len(aa)
        for w, f, brg, near, far, _ in aa:
            arms.append(struct.pack("<HBBbbbb", min(65535, int(w * 65536)), f, round(brg / 360 * 256) % 256, i8(near[0]),
                                    i8(near[1]), i8(far[0]), i8(far[1])))
    with open(path, "wb") as f:
        f.write(struct.pack("<4sIII", b"NRB1", date, len(heads), n) + b"".join(heads) + b"".join(arms))
    return 16 + 16 * len(heads) + 8 * n


def report(rings, skipped, size):
    C = collections.Counter
    public = lambda a: not a[1] & (SERVICE | PRIVATE)
    full = [r for r in rings if not r[3] & MINI]
    exits = lambda r: len(set(a[0] for a in r[4] if a[1] & OUT and public(a)))
    print("roundabouts:", len(full), "+ mini:", len(rings) - len(full), " left out:", dict(skipped))
    print("clockwise:", sum(1 for r in full if r[3] & CLOCKWISE), " ring over 450 m:", sum(1 for r in full if r[2] > 450))
    print("public exits:", sorted(C(exits(r) for r in full).items()))
    print("with a service road, track or closed road going out:", sum(1 for r in full if any(a[1] & OUT and not public(a) for a in r[4])))
    print("arms over 8:", sum(1 for r in full if len(r[4]) > 8), " most arms:", max((len(r[4]) for r in full), default=0))
    cells = C()
    for r in rings:
        cells[int(r[0] / 0.0054)] += 1
    print("most roundabouts in a 600 m band of latitude (what one search reads):", max(cells.values(), default=0))
    print("file: %.2f MB" % (size / 1e6))


def main():
    with gzip.open(sys.argv[1], "rt", encoding="utf-8") as f:
        raw = json.load(f)
    rings, skipped = build(raw)
    report(rings, skipped, write(rings, sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 0))


if __name__ == "__main__":
    main()
