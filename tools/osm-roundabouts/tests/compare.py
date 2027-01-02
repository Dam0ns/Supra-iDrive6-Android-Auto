# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""compare.py BASE BENCH: 4000 made-up cars before random roundabouts, the C++ search against nrb.py."""
import math, os, random, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from nrb import Base, IN, entry_for
b, rnd, q, want, truth = Base(sys.argv[1]), random.Random(1), [], [], []
rings = [r for r in b.rings if any(a.flags & IN for a in r.arms)]
for _ in range(4000):
    r = rnd.choice(rings)
    a = rnd.choice([a for a in r.arms if a.flags & IN])
    s = rnd.random()                                     # between the far and the near point
    x, y = (a.far[i] + (a.near[i] - a.far[i]) * s + rnd.gauss(0, 6) for i in (0, 1))
    h = (math.degrees(math.atan2(a.near[0] - a.far[0], a.near[1] - a.far[1])) + rnd.gauss(0, 7)) % 360
    lat, lon = r.lat + y / 111195, r.lon + x / 111195 / math.cos(math.radians(r.lat))
    g = max(0, math.hypot(x, y) - r.radius + rnd.gauss(0, 15))
    q.append("%.7f %.7f %.2f %.1f" % (lat, lon, h, g))
    m = entry_for(b, *map(float, q[-1].split()))
    want.append("%d %d %d" % (round(m[0].lat * 1e6), round(m[0].lon * 1e6), round(m[1].place * 65536)) if m else "-")
    truth.append("%d %d %d" % (round(r.lat * 1e6), round(r.lon * 1e6), round(a.place * 65536)))
p = subprocess.run([sys.argv[2], sys.argv[1]], input="\n".join(q), stdout=subprocess.PIPE, text=True, check=True)
got = p.stdout.split("\n")[:-1]
print("same answer as nrb.py: %d of %d" % (sum(x == y for x, y in zip(got, want)), len(want)))
print("made-up cars: right %d, wrong %d, not sure %d" % (sum(x == y for x, y in zip(got, truth)), sum(x != y and x != "-" for x, y in zip(got, truth)), got.count("-")))
