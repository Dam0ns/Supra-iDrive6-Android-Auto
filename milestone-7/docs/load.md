# Load on the head unit

What Android Auto and our own functions take of the head unit's CPU and memory, to decide what stays, what gets simpler
and what goes. Percents are always of the whole head unit: all cores busy = 100 %.

## In the log, all the time

`nbt-aad` reads the counters QNX keeps anyway, on a thread below everybody else's priority. Every 10 s it takes a few kernel
calls; once a minute it also looks through the process list and writes three lines:

    [Load] head unit 43.1 % busy in 60 s (busiest 10 s: 71.0 %), 2 cores, memory free 512 of 1024 MB (least 498)
    [Load] ours: nbt-aad 8.7 % (41.2 MB), kombi-player 3.1 % (12.0 MB); all: mm-renderer 9.9 %, nbt-aad 8.7 %, ...
    [Load] nbt-aad's threads: audio mixer 3.0 %, video 1.9 %, session 1.1 %, HUD 0.4 %, ...

`memory free -1`: not known; `[Load] free memory not known: ...` says why, once.

`HUD` is the thread that works out the HUD's content: maneuvers, roundabouts from OSM, alerts. `kombi-player` draws it and
says once a minute which part took how long: `AA_CLUSTER_LOAD ... icon=280/2240ms/worst12ms/1.87%` (runs / time / the
longest / of the head unit). Those are times from start to end, waiting for the graphics chip included.

Off: an empty file `no-load-log` in the data dir (looked at once a second). `grep -a "\[Load\]\|AA_CLUSTER_LOAD" nbt-aad.log`.

## The test: Settings > HUD > Debug > Tests > Load on the head unit

In P, with Android Auto running. `nbt-aad` starts `kombi-player --load-test`, a process of its own, which runs our functions one
by one with made-up data and works out what each takes at the highest rate it runs at while driving. It draws into
ordinary memory and not on the HUD, asks the car nothing, runs at priority 7 (nbt-aad and iDrive: 10) and rests four times
as long as it works. It ends when the car leaves P and after 3 minutes at the latest; a fault in it touches nothing else. It does
not start with less than 48 MB free.

The page shows the six greatest loads, the log all of them (`AA_LOAD`), `<data dir>/load-test.txt` the last result:

    AA_LOAD turn (HUD: maneuver and distance): 2.1 ms a call (worst 2.4, paced 2.6), at most 4.00 a second = 0.52 %

*Call* is the middle of nine measurements with many calls each; *paced* is one call after a pause, by the thread's CPU clock.
The higher one counts. The first line of the test says whether the CPU clock counts short work properly on this unit.
`live` rows are the player's own figures of the last minute it worked (kombi-player, above).

Not in the test: sending the picture to the HUD and reading the phone's map back, which need the graphics chip (they are in the
`live` rows), Android Auto's own picture and sound (they are in the minute's lines), the HUD demo (it logs its own cost).

## Reading it

A function's share is what the head unit would have more to spare without it. For a real figure of one switch, drive the
same road with it on and off and compare the minute's lines of `HUD` and `kombi-player`.
