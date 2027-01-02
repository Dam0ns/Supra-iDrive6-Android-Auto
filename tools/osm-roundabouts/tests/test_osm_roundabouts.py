# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""python -m unittest discover tools/osm-roundabouts/tests   (no packages needed)"""
import math, os, struct, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import build, nrb, replay

K = 111195.0


def raw_map(split=False, service=False, oneway_arm=False):
    """A ring of 20 m at 52 N 20 E, roads at bearings 180, 100, 60 and 330."""
    nodes, ways = {}, []
    ll = lambda b, r: (20 + r * math.sin(math.radians(b)) / (K * math.cos(math.radians(52))), 52 + r * math.cos(math.radians(b)) / K)
    ring = [180, 140, 100, 80, 60, 30, 0, 330, 290, 250, 210]     # anticlockwise from the south
    for i, b in enumerate(ring): nodes[str(i)] = ll(b, 20)
    t = {"highway": "tertiary", "junction": "roundabout"}
    ids = list(range(len(ring))) + [0]
    if split: ways += [{"id": 1, "n": ids[:5], "t": t}, {"id": 2, "n": ids[4:], "t": t}]
    else: ways.append({"id": 1, "n": ids, "t": t})
    for j, b in enumerate((180, 100, 60, 330)):
        n = 100 + 10 * j
        nodes[str(n)], nodes[str(n + 1)] = ll(b, 60), ll(b, 160)
        tags = {"highway": "tertiary"}
        if service and b == 100: tags = {"highway": "service"}
        if oneway_arm and b == 60: tags["oneway"] = "-1"          # drawn outwards, driven inwards
        ways.append({"id": 10 + j, "n": [ring.index(b), n, n + 1], "t": tags})
    return {"nodes": nodes, "ways": ways, "rings": [1, 2] if split else [1], "minis": {}}


def base_of(raw):
    rings, _ = build.build(raw)
    f = tempfile.NamedTemporaryFile(delete=False); f.close()
    size = build.write(rings, f.name, 20261229)
    assert size == os.path.getsize(f.name)
    b = nrb.Base(f.name); os.unlink(f.name)
    return b


class Tests(unittest.TestCase):
    def arm(self, r, bearing): return min(r.arms, key=lambda a: abs(nrb.turn(a.bearing, bearing)))

    def test_ring_and_exits(self):
        for split in (False, True):
            b = base_of(raw_map(split))
            self.assertEqual(len(b.rings), 1)
            r = b.rings[0]
            self.assertAlmostEqual(r.lat, 52, 4); self.assertAlmostEqual(r.radius, 20, delta=1.5)
            self.assertFalse(r.flags & nrb.CLOCKWISE)
            s = self.arm(r, 180)
            self.assertEqual([round(a.bearing / 10) * 10 for a in r.exits_from(s)], [100, 60, 330, 180])
            self.assertEqual([round(r.angle(s, a) / 10) * 10 for a in r.exits_from(s)], [80, 120, 210, 360])
            # Damian's example: in by one road, the third exit from there
            e = self.arm(r, 60)
            self.assertAlmostEqual(r.exits_from(e)[2].bearing, 100, delta=2)

    def test_service_and_oneway(self):
        r = base_of(raw_map(service=True)).rings[0]; s = self.arm(r, 180)
        self.assertEqual(len(r.exits_from(s)), 3); self.assertEqual(len(r.exits_from(s, True)), 4)
        r = base_of(raw_map(oneway_arm=True)).rings[0]
        self.assertEqual(self.arm(r, 60).flags, nrb.IN)
        self.assertEqual(len(r.exits_from(self.arm(r, 180))), 3)

    def test_entry(self):
        b = base_of(raw_map())
        for brg in (180, 100, 60, 330):
            q = math.radians(brg)
            lat, lon = 52 + 80 * math.cos(q) / K, 20 + 80 * math.sin(q) / (K * math.cos(math.radians(52)))
            r, a = nrb.entry_for(b, lat, lon, (brg + 180) % 360, 60)
            self.assertLess(abs(nrb.turn(a.bearing, brg)), 2)
            self.assertIsNone(nrb.entry_for(b, lat, lon, brg, 60))          # driving away
        self.assertIsNone(nrb.entry_for(b, 52.01, 20, 180))

    def test_replay(self):
        """A drive from the south out at 330, as log lines, 60 m of wrong start position."""
        b = base_of(raw_map()); r = b.rings[0]
        line = replay.template(r, self.arm(r, 180), self.arm(r, 330))
        line = [(0, -900)] + line + [(line[-1][0] * 8, line[-1][1] * 8)]
        out, t, d, enter = [], 0, 0.0, None
        total = sum(math.dist(p, q) for p, q in zip(line, line[1:]))
        while d < total:
            x = d
            for p, q in zip(line, line[1:]):
                l = math.dist(p, q)
                if x <= l: break
                x -= l
            here = (p[0] + (q[0] - p[0]) * x / l, p[1] + (q[1] - p[1]) * x / l)
            hd = math.degrees(math.atan2(q[0] - p[0], q[1] - p[1])) % 360
            if t == 0:
                raw = struct.pack(">ii", round((20 + 40 / K) / 360 * 2 ** 32), round((52 + (here[1] + 40) / K) / 360 * 2 ** 32)) + bytes([4, 6, 7, 0, 0, 0, 0, 0, 7, 234, 12, 27, 10, 0, 0])
                out.append("[MOSTLOG] 52/00 fkt=440 Status len=23: " + raw.hex(" "))
            if t == 2: out.append("nav step: 8006 t35 a225 n3 L0 u1 1 #1, 800 m, road")
            if enter is None and math.hypot(*here) < 24:
                enter = t + 0
                out.insert(len(out) - 2, "nav step: 8006 t35 a180 n2 L0 u1 1 #2, 900 m, road")
            out.append("[GPS] fix #%d 10:%02d:%02d (x) fix=4 speed=800 heading=%d" % (t + 1, t // 60, t % 60, round((360 - hd) / 360 * 256) % 256))
            t += 1; d += 8
        f = tempfile.NamedTemporaryFile("w", delete=False); f.write("\n".join(out)); f.close()
        import io, contextlib
        rings, _ = build.build(raw_map()); g = f.name + ".bin"; build.write(rings, g, 0)
        sys.argv = ["x", g, f.name]; s = io.StringIO()
        with contextlib.redirect_stdout(s): replay.main()
        os.unlink(f.name); os.unlink(g)
        self.assertIn("driven exit 3 of 4", s.getvalue()); self.assertIn("'sure': 1", s.getvalue()); self.assertNotIn("live_wrong': 1", s.getvalue())

    def test_ways(self):
        try: import osmium
        except ImportError: self.skipTest("needs osmium")
        import contextlib, gzip, io, json, ways
        from osmium.osm.mutable import Node, Way
        raw = raw_map()
        # the south road goes on for 3 km; a side road joins it 1 km before the ring from the right, a full turn
        for n, m in ((200, 1000), (201, 3000)): raw["nodes"][str(n)] = (20.0, 52 - m / K)
        raw["nodes"]["202"] = (20.01, 52 - 1000 / K)
        raw["ways"] += [{"id": 20, "n": [101, 200, 201], "t": {"highway": "tertiary"}}, {"id": 21, "n": [200, 202], "t": {"highway": "residential"}}]
        with tempfile.TemporaryDirectory() as d:
            p = lambda n: os.path.join(d, n)
            with gzip.open(p("raw.gz"), "wt") as f: json.dump(raw, f)
            w = osmium.SimpleWriter(p("m.osm.pbf"))
            for k, v in sorted((int(k), v) for k, v in raw["nodes"].items()): w.add_node(Node(id=k + 1, location=v, version=1))
            for x in raw["ways"]: w.add_way(Way(id=x["id"], nodes=[n + 1 for n in x["n"]], tags=x["t"], version=1))
            w.close()
            argv, sys.argv = sys.argv, ["ways.py", p("m.osm.pbf"), p("raw.gz"), p("w.bin"), "20261229"]
            try:
                with contextlib.redirect_stdout(io.StringIO()): ways.main()
            finally: sys.argv = argv
            b = open(p("w.bin"), "rb").read()
        magic, date, rings, arms, reach, cells, points, _ = struct.unpack_from("<4sIIIIIII", b)
        self.assertEqual((magic, date, rings, arms, len(b)), (b"NRW1", 20261229, 1, 4, 32 + 8 * cells + 8 + 6 * points))
        south = []
        for c in range(cells):
            (key, a), (_, e) = struct.iter_unpack("<II", b[32 + 8 * c:48 + 8 * c])
            for i in range(a, e):
                x, y, way, m, arm = struct.unpack_from("<BBBBH", b, 32 + 8 * cells + 8 + 6 * i); m = m * ways.STEP + ways.STEP // 2
                lat, lon = ((key >> 16) + (y + .5) / 256) * ways.CELL_LAT, ((key & 0xffff) + (x + .5) / 256) * ways.CELL_LON
                if abs(lon - 20) < 0.0001 and lat < 51.999: south.append((m, (52 - lat) * K - 20, way))
        self.assertEqual(sorted(m for m, _, _ in south), [m for m in range(ways.STEP // 2, 2980, ways.STEP) if m > 110])
        for m, real, way in south:
            self.assertLess(abs(m - real), 8); self.assertEqual(way, 0)


    def test_ways_limits(self):
        try: import osmium
        except ImportError: self.skipTest("needs osmium")
        import collections, ways
        def one(lon, arm=0, to_go=0):
            cells = collections.defaultdict(list)
            ways.sample([(52.0, lon), (52.002, lon)], 0.002 * K, to_go, arm, cells)
            return cells
        # west of Greenwich the column is negative: its low 16 bits, as the car looks for it
        self.assertEqual(list(one(-0.01)), [5200 << 16 | 0xffff])
        (point,), = one(20.0, (1 << 17) - 1).values()
        self.assertEqual(struct.unpack("<BBBBH", point)[3:], (0x80, 0xffff))
        for bad in ({"arm": 1 << 17}, {"to_go": 128 * ways.STEP}):
            reach, ways.REACH = ways.REACH, 1 << 20
            try: self.assertRaisesRegex(ValueError, "does not fit", one, 20.0, **bad)
            finally: ways.REACH = reach


if __name__ == "__main__":
    unittest.main()
