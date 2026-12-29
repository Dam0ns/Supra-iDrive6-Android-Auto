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
  Too fast in a section only changes the average's colour. `alert_show_s`, `alert_remind_m` (0 = never), `alert_remind_s` and
  `alert_quiet_m` in `hud-vector.conf` change this.
- To the side or behind, a small amber arrow after the distance points to the place, in steps of 45 degrees. Straight ahead
  and for a section there is none. Next to a limit sign it may take the place of the word; the icon says the same.
- An alert whose place is behind the car (`dir_deg` 113 to 247) is shown for 50 m more, by the car's speed, then hidden, however
  long the phone sends it. It comes back when the place is ahead again and nearer. A section is not hidden, nor is an unmarked
  car: it may be driving behind. Below 10 km/h the phone knows no direction: nothing changes. `alert_passed_m`, 0 = never hidden.
- `alert_from_m = 2000` makes an alert wait until it is 2 km away. Off (0) by default: Yanosik reports an unmarked car
  once, from 7 km and for 15 s, so it would never be seen. Sections and alerts without a distance never wait.
- Without a route: the alert has the whole picture until it ends, also before the media card.
- In an average speed section: the average (amber above the limit, red from 10 km/h above), the limit and the distance to the end.
- The factory navigation, another program on the cluster and the temperatures page still come first
  ([picture_priority.hpp](../src/cluster/video/picture_priority.hpp)). A HUD simulation hides alerts.

## Details of a report

Shown only when the phone sends them (keys `model`, `color`, `plate`, `age_s`, `rating` below); without them nothing changes.

- **Unmarked car.** Without a route: model and plate in the bottom line, the colour under the distance. On a route the line has
  no room for the distance and the plate together (Yanosik reports such a car from 7 km, for 15 s), so the model and plate come
  first, for 7 s, then the distance with the model. Near a maneuver the alert is folded after 4 s as any other. A long model name
  loses its last word; the plate is never cut. Yanosik itself knows only the make or kind, no colour or plate (checked by the
  patch's author, 24.12.2026): then the words stay as they were, "Nieozn. Skoda", with the distance from the start. `alert_car = off` turns it off, `alert_car_s` is the 7 s (0: never on a route).
- **Age.** "Policja 3 min", from an hour on "2 h". With a limit and an arrow only the age stays, or nothing. `alert_age = off`.
- **Dimmed.** From 60 minutes on, or at a rating of 3 of 10 or below, the alert has half the brightness and no reminder before
  it. It is never hidden. `alert_dim = off`, `alert_dim_min`, `alert_dim_rating`.

![Details of a report, made-up data](hud-preview/hud-alert-details.png)

Not tried in a car yet, above all how well a dimmed alert is seen in the sun.

## Colour by speed

Police, unmarked cars, cameras and average speed sections take their colour from the car's wheel speed and the alert's limit: grey
icon and white figures up to the limit, amber above it, red from 10 km/h above ([alert_speed.hpp](../src/cluster/video/alert_speed.hpp)).
Inside a section the average counts, not the speed. The colour goes down again 1 km/h lower, so that it does not flicker.
Without a limit or a speed the alert looks as before, and accidents, roadworks and hazards always do.

![Colour by speed and the hint, made-up data](hud-preview/hud-alert-speed.png)

Both at once, the colour and the direction arrow, with the tightest lines: ![alerts with arrows](hud-preview/hud-alert-arrows.png)

`alert_colour = off` turns it off; `alert_amber` (0 to 30, default 0) and `alert_red` (1 to 60, default 10) are the km/h above
the limit. In iDrive: Settings > HUD & car data > Alerts: colours and section.

## Speed hint in a section

While the average is above the limit, the line says what average the rest may have for the whole section to end at the limit:
"124 do 112" (English "124 max 112") for an average of 124. Without a route it is the bottom line. It is always below the limit.

There is no hint, only the average, when

- the section's start was not seen: neither its first datagram (`opp_stage` 1) nor the alert before it, 150 m or less ahead
- the car's speed was missing on the way, or the section's limit changed
- the averages of the car and the phone are more than 6 km/h apart
- the phone's distance to the end does not fit the way driven: it fell by over 200 m (or a tenth) more, or 200 m and a quarter less
- less than 300 m are driven or less than 200 m are left
- the phone's distance to the end has just jumped (more than 250 m): the hint is back 300 m later, worked out with the new distance
- it would be below 60 % of the limit: the car would only be in the way

The distance driven comes from the wheel speed, the rest from the phone. The factory speedometer shows a little more than the
wheel speed. `alert_hint = off` turns it off.

On the drive of 24.12.2026 the phone's distance to the end was about 750 m short at the start of both sections and right at the
end; perhaps it is a straight line. Too short a rest makes the hint lower, never too high. One section was silent for a few seconds
in the middle: up to 10 s do not end it, even if it comes back with another id. The hint itself was not on that drive yet; the
test repeats its distances.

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
| `opp_stage` | | 1 entry, 2 under way, 3 the last 500 m; 1 starts the speed hint |
| `model`, `color`, `plate` | | an unmarked car: "Superb", "czarny", "WZ 12345"; at most 31, 23 and 15 bytes, a longer plate is left out |
| `age_s` | | seconds since the report was made, at the moment of sending |
| `rating` | | what other drivers think of it, 0 to 10; missing: not known |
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
Host tests: `road_alert`, `alert_speed`, `test_road_alert_listener`, `test_pf_aa`, `hud_renderer`, `nav_vector`.
