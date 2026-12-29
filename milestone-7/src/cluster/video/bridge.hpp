// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "nav_vector.hpp"

extern "C" {

typedef void (*ClusterSetup)(void* session, unsigned channel);
typedef void (*ClusterFocus)(void* session, unsigned channel, bool focused, bool unsolicited);
typedef void (*ClusterAck)(void* session, unsigned channel);

void idriver_cluster_configure_acks(ClusterAck callback);
void idriver_cluster_drain_acks(void* session);
void idriver_cluster_tick(void* session);
unsigned idriver_cluster_ack_window();
void idriver_cluster_init(ClusterSetup setup, ClusterFocus focus);
// Result: 1 consumes setup/focus; 2 defers a queued media ACK; 0 uses stock dispatch.
int idriver_cluster_receive(void* session, unsigned channel, const uint8_t* bytes, size_t size);
void idriver_cluster_end();
const uint8_t* idriver_cluster_manifest(const uint8_t* bytes, size_t size);
// Media card (media_card.hpp): what the phone plays (state 2 = playing, times in seconds), the album art from
// MediaPlaybackMetadata field 4 (NULL / 0 = none), and whether an Android Auto route is up. Any thread.
void idriver_cluster_card_media(const char* title, const char* artist, const char* album, unsigned state,
                                unsigned position_s, unsigned duration_s);
void idriver_cluster_card_art(const uint8_t* bytes, size_t size);
void idriver_cluster_card_guidance(bool active);
void idriver_cluster_card_guidance_ended(bool ended);   // the phone said the guidance is over, not that it is rerouting
// The temperatures page (temps_card.hpp): tenths of a degree C, -32768 = no value (car/engine_temps.hpp). Any thread.
void idriver_cluster_card_temps(int oil, int coolant, int outside);
// Road alerts from the phone (road_alert.hpp, src/road_alert_listener.cpp): whether to listen, and one datagram; false =
// not understood. The listener's thread only.
bool idriver_cluster_alerts_wanted();
bool idriver_cluster_alert_packet(const char* text, size_t size);
// The gearbox oil temperature the warm-up dot waits for, C (hud-vector.conf warm_gearbox). Any thread.
int idriver_cluster_warm_gearbox();
// The car's wheel speed, m/s * 1000 (car/vehicle.hpp): the approach bar's length. Any thread.
void idriver_cluster_card_speed(int speed_e3);
// A GPS fix: the speed (m/s * 1000) and direction of travel (degrees * 1e6), for how long a roundabout stays on the HUD.
void idriver_cluster_card_fix(int speed_e3, int bearing_e6);
// ... and right after it the same fix's position (degrees * 1e7) and accuracy (mm), for the roundabout base. Any thread.
void idriver_cluster_card_place(int lat_e7, int lon_e7, unsigned accuracy_e3);
// The car's gear, each time it changes: P or not (the HUD demo). Any thread.
void idriver_cluster_card_park(bool park);
// The car is in P and does not move, or, with no word about the gear, says a speed of 0 (demo/gate.hpp).
bool idriver_cluster_car_stands();
// The car's day/night signal, each time it changes: the HUD's night colours. Any thread.
void idriver_cluster_night(bool night);
// A message of Android Auto's navigation channel as it came, without its id: kept for "Save this moment" (moment.hpp). Any thread.
void idriver_cluster_nav_message(unsigned id, const uint8_t* bytes, size_t size);
// The factory navigation has the cluster (cluster/nav_core.cpp): the picture steps back (picture_priority.hpp).
void idriver_cluster_card_oem(bool active);

} // extern "C"

// The vector HUD (hud_renderer.hpp): the next maneuver from Android Auto's navigation status (cluster/nav_core.cpp),
// NULL when there is none. Only the maneuver fields are taken; the cruise card's are filled in here. Any thread.
void idriver_cluster_nav(const aa_cluster::NavVectorFields* f);
