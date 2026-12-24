// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_ROAD_ALERT_LISTENER_HPP
#define NBT_ROAD_ALERT_LISTENER_HPP

namespace nbt {

// Receives road alerts from an app on the phone: UDP 41955, one JSON object per datagram (docs/road-alerts.md). The
// thread sleeps until hud-vector.conf has `alerts = on` and the drawn HUD is on; only then is the port open.
void roadAlertsStart();
void roadAlertsStop();   // closes the port again, also in the packet filter

// Who may send: this machine and the car's own two Wi-Fi networks (CarPlay hotspot, Wi-Fi Direct group). Host order.
inline bool roadAlertSender(unsigned ip) {
    return (ip >> 24) == 127 || (ip >> 8) == 0xAC10E0u /* 172.16.224 */ || (ip >> 8) == 0xAC10DEu /* 172.16.222 */;
}

} // namespace nbt

#endif
