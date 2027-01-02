# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Checks the base against real drives: nbt-aad.log with GPS fixes, navigation steps and, from the MOST log, some positions.
usage: python replay.py [--feed drives.txt] roundabouts.bin nbt-aad.log [more logs, in the order driven]
--feed writes the roundabouts found, fix by fix, for tests/guide_replay.cpp. That file HOLDS POSITIONS: keep it private.
The log hides positions in its own lines. The MOST log holds the first 200 or so of each run; from there the way is reckoned
from speed and heading (one fix a second) and put right at every roundabout found. Prints no positions and no names."""
import math, re, struct, sys
from nrb import Base, CLOCKWISE, IN, LAT_M, MINI, OUT, PRIVATE, SERVICE, entry_for, turn

FIX = re.compile(rb"\[GPS\] fix #(\d+) (\d\d):(\d\d):(\d\d) .* speed=(-?\d+) heading=(\d+)")
STEP = re.compile(rb"nav step: \S+ t(\d+) a(\d+|-) n(\d+|-) .*?#(\d+), (\d+) m")
RAW = re.compile(rb"52/00 fkt=440 .*len=23: ((?:[0-9A-Fa-f]{2} ?){23})")
ENTER = {30, 32, 33, 34, 35, 43, 45}
GPS_LATE = 2                                    # fixes come about 2 s behind the car


def read(path):
    runs, steps, spots = [[]], [], {}
    for line in open(path, "rb").readlines():
        f = FIX.search(line)
        if f:
            n, h, mi, s, v, hd = (int(x) for x in f.groups())
            t = h * 3600 + mi * 60 + s
            if runs[-1]:
                gap, still = t - runs[-1][-1][0], v < 50 and runs[-1][-1][1] < 0.5     # parked: only every fifth is logged
                if gap == 0:
                    continue
                if not still and not 0 < gap <= 6:                             # parked, it stays where it was
                    runs.append([])
            runs[-1].append((t, v / 100.0, (360 - hd * 360 / 256) % 360))
            continue
        f = RAW.search(line)
        if f:
            b = bytes.fromhex(f.group(1).decode().replace(" ", ""))
            lon, lat = struct.unpack(">ii", b[:8])
            if lat != -1:
                for k in (len(runs) - 1, len(runs)):         # this run, or the one just starting: a log may hold several days
                    spots[k, b[20] * 3600 + b[21] * 60 + b[22]] = (lat * 360 / 2 ** 32, lon * 360 / 2 ** 32)
            continue
        f = STEP.search(line)
        if f and runs[-1]:
            num = lambda x: None if x == b"-" else int(x)
            steps.append((len(runs) - 1, len(runs[-1]) - 1, int(f[1]), num(f[2]), num(f[3]), int(f[4]), int(f[5])))
    return runs, steps, spots


def reckon(run):
    """Metres east and north of the run's start at every fix."""
    x = y = 0.0
    out, way = [(0.0, 0.0)], [0.0]
    for a, b in zip(run, run[1:]):
        v = (a[1] + b[1]) / 2 * max(1, min(6, b[0] - a[0]))
        h = math.radians(a[2] + turn(a[2], b[2]) / 2)
        x += v * math.sin(h)
        y += v * math.cos(h)
        way.append(way[-1] + v)
        out.append((x, y))
    return out, way


def bend(run, way, t):
    lo = hi = t
    while lo > 0 and way[t] - way[lo] < 30: lo -= 1
    while hi < len(run) - 1 and way[hi] - way[t] < 70: hi += 1
    return sum(abs(turn(a[2], b[2])) for a, b in zip(run[lo:hi], run[lo + 1:hi + 1]))


def template(r, a, e):
    """The line driven from arm a to arm e, metres from the centre."""
    s = -1 if r.flags & CLOCKWISE else 1
    ang = lambda p: math.atan2(p[1], p[0])
    a0, a1 = ang(a.near), ang(e.near)
    sweep = (s * (a1 - a0)) % (2 * math.pi) or 2 * math.pi
    want = ((e.place - a.place) % 1.0 or 1.0) * 2 * math.pi
    if abs(sweep - want) > math.pi:
        sweep += 2 * math.pi if want > sweep else -2 * math.pi
    q = max(r.radius, 3.0)
    n = max(3, int(sweep / 0.3))
    lead = min(0.25, sweep / 6)
    arc = [(q * math.cos(a0 + s * (lead + (sweep - 2 * lead) * i / n)), q * math.sin(a0 + s * (lead + (sweep - 2 * lead) * i / n))) for i in range(n + 1)]
    return [a.far, a.near] + arc + [e.near, e.far]


def fit(track, line, start, reach):
    """Moves the track onto the line: (rms, dx, dy)."""
    dx, dy = start
    err = 1e9
    for _ in range(12):
        sx = sy = se = 0.0
        for p in track:
            x, y = p[0] + dx, p[1] + dy
            best = None
            for a, b in zip(line, line[1:]):
                vx, vy = b[0] - a[0], b[1] - a[1]
                l = vx * vx + vy * vy
                t = max(0.0, min(1.0, ((x - a[0]) * vx + (y - a[1]) * vy) / l)) if l else 0.0
                qx, qy = a[0] + t * vx - x, a[1] + t * vy - y
                d = qx * qx + qy * qy
                if best is None or d < best[0]:
                    best = (d, qx, qy)
            se += best[0]; sx += best[1]; sy += best[2]
        dx += sx / len(track); dy += sy / len(track)
        new = math.sqrt(se / len(track))
        if err - new < 0.01:
            break
        err = new
    return new, dx, dy


def main():
    feed = None
    if sys.argv[1] == "--feed":
        feed = open(sys.argv[2], "w")
        del sys.argv[1:3]
    base = Base(sys.argv[1])
    total = dict(steps=0, not_reached=0, no_position=0, no_ring=0, unclear=0, sure=0, live_right=0, live_wrong=0, live_unsure=0, n_same=0,
                 n_all_same=0, n_seen=0, angle_seen=0, angle_ok=0)
    offs = []
    runs, steps, spots_of = [], [], []                # all logs in the order given: a drive may start where the last log ended
    for path in sys.argv[2:]:
        more, st, spots = read(path)
        print("== log: %d runs, %d fixes, %d steps, %d positions" % (len(more), sum(map(len, more)), len(st), len({t for _, t in spots})))
        steps += [(s[0] + len(runs),) + s[1:] for s in st]
        spots_of += [{t: at for (k, t), at in spots.items() if k == n} for n in range(len(more))]
        runs += more
    if runs:
        known, left = {}, {}                          # run -> known places, roundabouts not placed yet
        reckoned = [reckon(run) for run in runs]
        def parked(a, b):                             # run b starts where run a ended
            if not runs[a] or not runs[b] or not known[a if known.get(a) else b]:
                return False
            u, v = runs[a][-1], runs[b][0]
            return u[1] < 3 and v[1] < 3 and abs(turn(u[2], v[2])) < 25
        def at_end(ri, j):                            # the closest known place, brought to fix j
            pos, way = reckoned[ri]
            r = min(known[ri], key=lambda r: abs(way[j] - way[r[0]]) + r[3])
            return (j, r[1] + (pos[j][1] - pos[r[0]][1]) / LAT_M, r[2] + (pos[j][0] - pos[r[0]][0]) / (LAT_M * math.cos(math.radians(r[1]))),
                    abs(way[j] - way[r[0]]) + r[3])
        # forwards, backwards and forwards again: a place found in one run helps its neighbours
        order = list(range(len(runs))) + list(range(len(runs) - 1, -1, -1)) + list(range(len(runs)))
        for turn_no, ri in enumerate(order):
            run = runs[ri]
            pos, way = reckoned[ri]
            if not run:
                known[ri], left[ri] = [], []
                continue
            if ri not in known:
                here = sorted(s for s in steps if s[0] == ri)
                known[ri] = [(j, *spots_of[ri][f[0]], 0) for j, f in enumerate(run) if f[0] in spots_of[ri]]     # (fix, lat, lon, metres reckoned)
                left[ri] = []
                for a, b in zip(here, here[1:]):
                    if a[2] not in ENTER or b[5] == a[5]:
                        continue
                    total["steps"] += 1
                    gone = way[b[1]] - way[a[1]]
                    if gone < max(30, a[6] - 150):
                        total["not_reached"] += 1             # a new route or a new number, not a roundabout driven
                        continue
                    left[ri].append((b[1], a))
            refs = known[ri]
            if ri and known.get(ri - 1) and parked(ri - 1, ri) and not any(r[0] < 5 for r in refs):
                refs.append(at_end(ri - 1, len(runs[ri - 1]) - 1)); refs[-1] = (0,) + refs[-1][1:]
            if ri + 1 < len(runs) and known.get(ri + 1) and parked(ri, ri + 1) and not any(r[0] > len(run) - 6 for r in refs):
                refs.append(at_end(ri + 1, 0)); refs[-1] = (len(run) - 1,) + refs[-1][1:]
            todo, left[ri] = left[ri], []
            while todo:
                if not refs:
                    left[ri] = todo
                    break
                # the one closest by road to a known place first: before or after it
                drift, i, st, ref = min(((abs(way[i] - way[r[0]]) + r[3], i, st, r) for i, st in todo for r in refs), key=lambda x: x[:2])
                todo.remove((i, st))
                if drift > 12000:
                    left[ri] = todo + [(i, st)]
                    break
                k = LAT_M * math.cos(math.radians(ref[1]))
                place = lambda j: (ref[1] + (pos[j][1] - pos[ref[0]][1]) / LAT_M, ref[2] + (pos[j][0] - pos[ref[0]][0]) / k)
                t = min(i + GPS_LATE, len(run) - 1)
                lat, lon = place(t)
                reach = 50 + 0.03 * drift
                fits = []
                for d, r, _ in base.near(lat, lon, reach + 60):
                    if d > r.radius + reach:
                        continue
                    lo = t
                    while lo > 0 and way[t] - way[lo] < 70: lo -= 1
                    hi = t
                    while hi < len(run) - 1 and way[hi] - way[t] < r.length + 90: hi += 1
                    kr = LAT_M * math.cos(math.radians(r.lat))
                    for a in r.arms:
                        if not a.flags & IN: continue
                        for e in r.arms:
                            if not e.flags & OUT: continue
                            line = template(r, a, e)
                            round_ = ((e.place - a.place) % 1.0 or 1.0) * r.length
                            tr = []
                            for j in range(lo, hi + 1):
                                if way[j] - way[t] > round_ + 70: break
                                la, lo_ = place(j)
                                tr.append(((lo_ - r.lon) * kr, (la - r.lat) * LAT_M))
                            if len(tr) < 5: continue
                            head = turn(run[lo][2], math.degrees(math.atan2(a.near[0] - a.far[0], a.near[1] - a.far[1])))
                            back = turn(run[min(hi, lo + len(tr) - 1)][2], math.degrees(math.atan2(e.far[0] - e.near[0], e.far[1] - e.near[1])))
                            if abs(head) > 60 or abs(back) > 60: continue
                            # with a drift: start from the track's middle on the ring's middle too
                            best = min(fit(tr, line, s0, reach) for s0 in ((0.0, 0.0), (-tr[t - lo][0] + a.near[0] * 0.5, -tr[t - lo][1] + a.near[1] * 0.5)))
                            move = math.hypot(best[1], best[2])
                            if move > reach: continue
                            fits.append((best[0] + 3.0 * move / reach, best[0], move, id(e), r, a, e, best))
                fits.sort(key=lambda f: f[:4])
                name = "step t%d a%s n%s, %5.0f m reckoned" % (st[2], st[3], st[4], drift)
                near = min((max(0, d - r.radius) for d, r, _ in base.near(lat, lon, 1500)), default=1500)
                if not fits or fits[0][1] > 6:
                    if turn_no < len(order) - len(runs) + ri and turn_no < 2 * len(runs):
                        left[ri].append((i, st))          # perhaps a closer known place turns up
                        continue
                    total["no_ring"] += 1
                    print(name, "- no roundabout fits%s, nearest %.0f m away, allowed %.0f, turned %.0f deg in 100 m" % (
                        " (best %.0f m)" % fits[0][1] if fits else "", near, reach, bend(run, way, t)))
                    continue
                _, rms, move, _, r, a, e, best = fits[0]
                other = [f for f in fits if (f[5] is not a or f[6] is not e) and abs(f[5].place - a.place) + abs(f[6].place - e.place) > 1e-6 or f[4] is not r]
                gap = other[0][0] - fits[0][0] if other else 99
                clear = gap > 1.5
                total["sure" if clear else "unclear"] += 1
                pub, every = r.exits_from(a), r.exits_from(a, True)
                idx = lambda l: next((n for n, x in enumerate(l, 1) if x.place == e.place), 0)
                n, n_all, ang = idx(pub), idx(every), r.angle(a, e)
                note = ""
                if clear:
                    kr = LAT_M * math.cos(math.radians(r.lat))
                    ref = (t, lat + best[2] / LAT_M, lon + best[1] / kr, 0)
                    refs.append(ref)
                    # as the car would do it live: about 5 s before the way in, from late fixes, 8 m of made-up error either way
                    tt = max(0, i - 5)
                    v = run[tt][1] * GPS_LATE
                    base_p = (ref[1] + (pos[tt][1] - pos[t][1]) / LAT_M, ref[2] + (pos[tt][0] - pos[t][0]) / kr)
                    got = []
                    for ex, ny in ((0, 0), (8, 0), (-8, 0), (0, 8), (0, -8)):
                        h = math.radians(run[tt][2])
                        g = entry_for(base, base_p[0] + (v * math.cos(h) + ny) / LAT_M, base_p[1] + (v * math.sin(h) + ex) / kr, run[tt][2])
                        got.append("unsure" if g is None else "right" if g[0] is r and abs(g[1].place - a.place) < 1e-6 else "wrong")
                    for g in got: total["live_" + g] += 1
                    note = "live " + "/".join(got)
                    if feed:
                        feed.write("S %d %d %d\n" % (st[2], st[3] or 0, st[4] or 0))
                        end = min(i + GPS_LATE, len(run) - 1)
                        for j in range(max(0, i - 600, st[1]), min(len(run), i + 40)):
                            togo = way[end] - way[min(j + GPS_LATE, end)]
                            feed.write("F %.7f %.7f %d %.1f %d\n" % (
                                ref[1] + (pos[j][1] - pos[t][1]) / LAT_M, ref[2] + (pos[j][0] - pos[t][0]) / kr,
                                run[j][1] * 100, run[j][2], togo if j < i else -1))
                    if st[4]:
                        total["n_seen"] += 1
                        total["n_same"] += n == st[4]
                        total["n_all_same"] += n_all == st[4]
                    if st[3]:
                        total["angle_seen"] += 1
                        total["angle_ok"] += abs(turn(ang, st[3])) <= 50
                        offs.append(abs(turn(ang, st[3])))
                print(name, "- fit %.1f m, moved %.0f m, next best +%.1f%s: driven exit %d of %d public (%d of %d with service), angle %.0f %s" % (
                    rms, move, gap, "" if clear else " UNCLEAR", n, len(pub), n_all, len(every), ang, note))
    total["no_position"] = sum(map(len, left.values()))
    print("==", total)
    if offs:
        offs.sort()
        print("angle, Google against OSM: middle %.0f, 90 %% within %.0f, most %.0f deg" % (offs[len(offs) // 2], offs[int(len(offs) * .9)], offs[-1]))


if __name__ == "__main__":
    main()
