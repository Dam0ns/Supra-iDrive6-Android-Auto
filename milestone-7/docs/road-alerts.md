<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Road alerts on the HUD

An app on the phone can put road alerts (police, speed cameras, average speed sections, accidents) on the drawn HUD.
Android Auto carries no such data, so the app sends it itself, over the Wi-Fi the phone already has with the car.

**Off by default.** "Road alerts (Yanosik)" in iDrive (Settings > HUD & car data), or `alerts = on` above any `[profile]` in `hud-vector.conf` ([hud-vector.md](hud-vector.md)) opens the
port; it also needs the HUD beta or `vector = on`, and Android Auto running with its cluster picture. Read live.

![Alerts, made-up data](hud-preview/hud-alerts.png)

## What is shown

- With a route: the alert takes the road name's line. The maneuver, lanes and car status stay.
- Near a maneuver (the amber bar counts down) the road name matters more. A new alert has the line for 4 s and is then
  folded: a small icon and the distance, or the section's average, at the end of the road name's line. A camera, a
  section's start or a patrol comes back once for 3 s, 300 m before it, but not less than 150 m before the maneuver.
  Too fast in a section only turns the average red. `alert_show_s`, `alert_remind_m` (0 = never), `alert_remind_s` and
  `alert_quiet_m` in `hud-vector.conf` change this.
- To the side or behind, a small amber arrow after the distance points to the place, in steps of 45 degrees. Straight ahead
  and for a section there is none. Next to a limit sign it may take the place of the word; the icon says the same.
- `alert_from_m = 2000` makes an alert wait until it is 2 km away. Off (0) by default: Yanosik reports an unmarked car
  once, from 7 km and for 15 s, so it would never be seen. Sections and alerts without a distance never wait.
- Without a route: the alert has the whole picture until it ends, also before the media card.
- In an average speed section: the average (red above the limit), the limit and the distance to the end.
- The factory navigation, another program on the cluster and the temperatures page still come first
  ([picture_priority.hpp](../src/cluster/video/picture_priority.hpp)). A HUD simulation hides alerts.

## Protocol, version 1

One UDP datagram to port **41955** is one flat JSON object, UTF-8, at most 512 bytes. Send to the car's address on the
network Android Auto uses: `172.16.224.1` (CarPlay hotspot) or `172.16.222.1` (Wi-Fi Direct).

```json
{"v":1,"src":"yanosik","id":"12345678","state":"alert","type":"POLICE","raw_type":"DynamicPolice","dist_m":600,"limit":70,"avg_kmh":0,"ttl_ms":4000,"ts":1734950000000}
```

| Key | Needed | Meaning |
|---|---|---|
| `v` | yes | 1; anything else is refused |
| `id` | yes | the same for the whole alert, at most 31 bytes; may be empty in `clear` |
| `state` | yes | `alert`: ahead; `opp`: inside an average speed section; `clear`: over |
| `type` | not in `clear` | `POLICE` `UNMARKED` `SPEEDCAM` `REDLIGHT` `OPP` `ACCIDENT` `ROADWORK` `HAZARD`; others: a general warning |
| `ts` | yes | the phone's clock in ms, only for the order of datagrams |
| `raw_type` | | the app's own class, for a more exact text (`UndercoverSkoda`: "Nieozn. Skoda") |
| `dist_m` | | metres to the alert, in a section to its end; negative or missing: not shown |
| `dir_deg` | | where it lies as seen from the car, 0 to 359 degrees clockwise from the driving direction; missing: not known, no arrow |
| `limit` | | km/h; 0: no sign |
| `avg_kmh` | | average in a section; 0: not known yet |
| `opp_stage` | | 1 entry, 2 under way, 3 the last 500 m; carried, not drawn |
| `ttl_ms` | | the alert ends this long after its last datagram, by the car's clock; kept within 1 to 10 s |

Unknown keys are skipped whatever their value, a fraction is cut off. `src` is not checked.

- The same `id` and `state` update the alert; another one replaces it.
- `clear` ends the alert with its `id`, or any with an empty `id`. Repeating it is harmless. A section with more than
  300 m left stays 3 s longer: the phone may lose it on the way and have it back at once.
- A datagram up to 30 s older than the last one (`ts`) was overtaken and is dropped. A larger step back is a new clock.
- Repeat the alert at least every 1.5 s with a `ttl_ms` of 4000: UDP may lose some.

## The car's packet filter

The car blocks everything but a few ports. While alerts are on and the filter is enabled, nbt-aad loads the car's own
`pf.conf` plus two lines (UDP 41955 from `172.16.224/24` on `uap0`, `172.16.222/24` on `wfd0`) into the **running** filter.
`pf.conf` on disk is only read. If the running filter passes Android Auto but the file would not, or pfctl rejects the
rules, nothing is loaded and the log says so.

Half a minute after alerts are turned off or Android Auto ends, and when nbt-aad stops, the plain `pf.conf` is loaded
again. If nbt-aad crashed with the port open, its next start closes it after the same half minute (a file in RAM,
`nbt-aad-alerts-open`, says so); a restart of the head unit always does.
That waits when the filter is off by then, or when `pf.conf` has lost the Android Auto rules the running filter has:
loading it would cut the phone off. Until then nothing listens on the port.

Only the car's two Wi-Fi networks and the unit itself are heard. There is no password: whoever is on the car's Wi-Fi
could show a false alert, and nothing more than that.

## Trying it

```sh
printf '%s' '{"v":1,"id":"1","state":"alert","type":"SPEEDCAM","dist_m":400,"limit":50,"ttl_ms":4000,"ts":1}' | nc -u -w1 172.16.224.1 41955
```

The log has `[Alerts] listening on UDP 41955`, what became of the filter, the first good and the first refused datagram,
and `[AA cluster] road alert: ...` for each new alert.

Tried in a G31 (CarPlay hotspot, 2026-12-23): test alerts sent by a phone app reached the HUD through the filter.
On the road on 2026-12-24: two average speed sections and two unmarked cars. Not tried yet: Wi-Fi Direct (`wfd0`), the arrow.
Host tests: `road_alert`, `test_road_alert_listener`, `test_pf_aa`, `hud_renderer`, `nav_vector`.
