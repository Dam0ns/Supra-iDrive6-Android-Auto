# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""The monthly job: a new map of Poland -> a new roundabouts.bin and roundabout-ways.bin (they belong
together). Needs Python 3.10+ and the packages `osmium` and `numpy`.
usage: python update.py FOLDER [--force] [--delete-map]
Downloads only when Geofabrik's file has changed, checks its MD5, builds next to the old base and swaps it in only when it
looks sane (not under 95 % of the old one's roundabouts, 5000 at least). The last base stays as roundabouts-old.bin."""
import email.utils, hashlib, os, struct, subprocess, sys, time, urllib.request

URL = os.environ.get("OSM_URL", "https://download.geofabrik.de/europe/poland-latest.osm.pbf")
LEAST = int(os.environ.get("OSM_LEAST", "5000"))
HERE = os.path.dirname(os.path.abspath(__file__))


def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        while b := f.read(1 << 20):
            h.update(b)
    return h.hexdigest()


def rings(path):
    with open(path, "rb") as f:
        magic, date, n, arms = struct.unpack("<4sIII", f.read(16))
    return (n, date) if magic == b"NRB1" and os.path.getsize(path) == 16 + 16 * n + 8 * arms else (0, 0)


def main():
    folder, opts = sys.argv[1], sys.argv[2:]
    p = lambda n: os.path.join(folder, n)
    pbf, raw, new, live, old = map(p, ("poland-latest.osm.pbf", "rings-raw.json.gz", "roundabouts-new.bin", "roundabouts.bin", "roundabouts-old.bin"))
    ways_new, ways_live, ways_old = map(p, ("roundabout-ways-new.bin", "roundabout-ways.bin", "roundabout-ways-old.bin"))
    with urllib.request.urlopen(URL + ".md5", timeout=60) as r:
        want = r.read().split()[0].decode()
    with urllib.request.urlopen(urllib.request.Request(URL, method="HEAD"), timeout=60) as r:
        date = int(time.strftime("%Y%m%d", email.utils.parsedate(r.headers["Last-Modified"])))
    have, have_date = rings(live) if os.path.exists(live) else (0, 0)
    if have and have_date >= date and os.path.exists(ways_live) and "--force" not in opts:
        print("the base is up to date:", have_date)
        return
    if not os.path.exists(pbf) or md5(pbf) != want:
        print("downloading the map of", date, flush=True)
        with urllib.request.urlopen(URL, timeout=120) as r, open(pbf + ".part", "wb") as f:
            while b := r.read(1 << 20):
                f.write(b)
        if md5(pbf + ".part") != want:
            os.remove(pbf + ".part")
            sys.exit("the download is damaged: the old base stays")
        os.replace(pbf + ".part", pbf)
    for cmd in (["extract.py", pbf, raw], ["build.py", raw, new, str(date)], ["ways.py", pbf, raw, ways_new, str(date)]):
        subprocess.run([sys.executable, os.path.join(HERE, cmd[0])] + cmd[1:], check=True)
    n, _ = rings(new)
    if n < LEAST or n < have * 0.95:
        sys.exit("only %d roundabouts, %d before: the old base stays, look at roundabouts-new.bin" % (n, have))
    with open(ways_new, "rb") as f:                                # made for this very base
        if struct.unpack("<4sII", f.read(12)) != (b"NRW1", date, n):
            sys.exit("the roads do not belong to the new base: the old ones stay")
    for a, b, c in ((live, old, new), (ways_live, ways_old, ways_new)):
        if os.path.exists(a):
            os.replace(a, b)
        os.replace(c, a)
    if "--delete-map" in opts:
        os.remove(pbf)
    print("new base: %d roundabouts (%d before), map of %d" % (n, have, date))


if __name__ == "__main__":
    main()
