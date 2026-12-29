# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Reads roundabouts.bin (build.py) and answers what the car will ask: which roundabout, which way in, which exit."""
import bisect, math, struct

IN, OUT, SERVICE, PRIVATE = 1, 2, 4, 8
CLOCKWISE, MINI = 1, 2
LAT_M = 111195.0


def turn(a, b):
    """b - a in degrees, -180..180."""
    return (b - a + 180) % 360 - 180


def to_segment(p, a, b):
    vx, vy = b[0] - a[0], b[1] - a[1]
    l = vx * vx + vy * vy
    t = max(0.0, min(1.0, ((p[0] - a[0]) * vx + (p[1] - a[1]) * vy) / l)) if l else 0.0
    return math.hypot(p[0] - a[0] - t * vx, p[1] - a[1] - t * vy)


class Arm:
    __slots__ = ("place", "flags", "bearing", "near", "far")


class Ring:
    __slots__ = ("lat", "lon", "length", "flags", "arms", "radius")

    def exits_from(self, entry, all_roads=False):
        """The exits in the order they are passed from entry; roads leaving at one point are one exit. The last is back out."""
        seen, out = set(), []
        for a in sorted((a for a in self.arms if a.flags & OUT and (all_roads or not a.flags & (SERVICE | PRIVATE))),
                        key=lambda a: ((a.place - entry.place) % 1.0) or 1.0):
            if a.place not in seen:
                seen.add(a.place)
                out.append(a)
        return out

    def angle(self, entry, exit_):
        """Degrees driven round, as Android Auto counts them: 90 right, 180 straight on, 270 left (anticlockwise traffic)."""
        d = turn(0, exit_.bearing - entry.bearing) % 360
        return (d if self.flags & CLOCKWISE else 360 - d) % 360 or 360


class Base:
    def __init__(self, path):
        d = open(path, "rb").read()
        magic, self.date, n, m = struct.unpack_from("<4sIII", d)
        assert magic == b"NRB1" and len(d) == 16 + 16 * n + 8 * m, "not a roundabout base"
        self.rings = []
        for i in range(n):
            lat, lon, first, length, arms, flags = struct.unpack_from("<iiIHBB", d, 16 + 16 * i)
            r = Ring()
            r.lat, r.lon, r.length, r.flags, r.arms = lat / 1e6, lon / 1e6, length / 10, flags, []
            r.radius = r.length / 2 / math.pi
            for j in range(first, first + arms):
                w, f, b, nx, ny, fx, fy = struct.unpack_from("<HBBbbbb", d, 16 + 16 * n + 8 * j)
                a = Arm()
                a.place, a.flags, a.bearing, a.near, a.far = w / 65536, f, b * 360 / 256, (nx * 2, ny * 2), (fx * 2, fy * 2)
                r.arms.append(a)
            self.rings.append(r)
        self.lats = [r.lat for r in self.rings]

    def near(self, lat, lon, metres):
        """(distance, ring, car's place in metres from its centre), nearest first."""
        out, k = [], LAT_M * math.cos(math.radians(lat))
        for i in range(bisect.bisect_left(self.lats, lat - metres / LAT_M), bisect.bisect_right(self.lats, lat + metres / LAT_M)):
            r = self.rings[i]
            p = ((lon - r.lon) * k, (lat - r.lat) * LAT_M)
            d = math.hypot(*p)
            if d <= metres:
                out.append((d, r, p))
        return sorted(out, key=lambda x: x[0])


def entry_for(base, lat, lon, heading, to_go=None, reach=250.0, sure=3.0, worst=12.0):
    """The way in the car is on: (ring, arm) or None when not sure. to_go: metres to the maneuver, if known."""
    cand = []
    for d, r, p in base.near(lat, lon, reach):
        if d > r.radius + 15 and abs(turn(heading, math.degrees(math.atan2(-p[0], -p[1])))) > 80:
            continue                                                       # behind the car or beside it
        for a in r.arms:
            if not a.flags & IN:
                continue
            u = (a.near[0] - a.far[0], a.near[1] - a.far[1])
            inner = (a.near[0] * 0.35, a.near[1] * 0.35)
            outside = (a.far[0] - 2 * u[0], a.far[1] - 2 * u[1])
            off = min(to_segment(p, outside, a.far), to_segment(p, a.far, a.near), to_segment(p, a.near, inner))
            if to_segment(p, a.near, inner) <= off:
                way = math.degrees(math.atan2(-a.near[0], -a.near[1]))
            else:
                way = math.degrees(math.atan2(u[0], u[1]))
            s = (off / 12.0) ** 2 + (turn(heading, way) / 20.0) ** 2
            if to_go is not None:
                s += ((d - r.radius - to_go) / 40.0) ** 2
            if a.flags & (SERVICE | PRIVATE):
                s += 2.0
            cand.append((s, id(a), r, a))
    cand.sort(key=lambda c: c[:2])
    if not cand or cand[0][0] > worst or (len(cand) > 1 and cand[1][0] - cand[0][0] < sure):
        return None
    return cand[0][2], cand[0][3]
