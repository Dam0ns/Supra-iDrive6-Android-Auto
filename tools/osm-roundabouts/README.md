# Roundabouts from OpenStreetMap

A trial on the computer: real roundabout shapes for the HUD. Nothing here runs in the car or is part of a package yet.

| File | What it does |
| --- | --- |
| `extract.py` | Poland's `.osm.pbf` → the roundabouts and the roads touching them. Finds them by the tags `junction=roundabout`, `junction=circular` and `highway=mini_roundabout`. About 3.5 minutes. |
| `build.py` | → `roundabouts.bin`: centre, ring length, and per arm its place, way in / way out, bearing and two points of the road |
| `ways.py` | → `roundabout-ways.bin`: which way in every stretch of road leads to, and how far it is, up to 6 km before; 4.2 MB. About 3.5 minutes and 2.7 GB of memory |
| `update.py` | The monthly job: download, check, the three steps above, swap the file in only when it looks sane |
| `nrb.py`, `milestone-7/src/cluster/video/roundabout_db.hpp` | Reading it, and "which way in is the car on?" in Python and C++98 |
| `replay.py` | Checks the base against logs of real drives. Prints no positions or names |

```sh
pip install osmium numpy
python update.py FOLDER                                  # monthly
python replay.py FOLDER/roundabouts.bin nbt-aad.log
python -m unittest discover tests                        # no packages needed
g++ -std=gnu++98 -O2 -o bench tests/bench.cpp && python tests/compare.py FOLDER/roundabouts.bin ./bench
```

How an exit is chosen: the way in comes from the car's position and heading, the exit number from Google Maps or Waze.
Exits are counted from the way in, in driving order. When the way in is not sure, today's icon should stay.

Known limits: Google sometimes counts a service road as an exit, so its angle has to agree with the exit chosen. Seventeen
rings in Poland are not closed in the map and are left out.

Map data © OpenStreetMap contributors, [ODbL](https://opendatacommons.org/licenses/odbl/). A base given to others must stay
under the ODbL, with this credit. The maps and bases themselves are not kept in this repository.
