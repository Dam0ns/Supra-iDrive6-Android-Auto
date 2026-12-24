// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// "Save this moment" (moment.hpp) between the iDrive app and nbt-aad: files in RAM. The app writes kMomentRequest;
// nbt-aad takes it away at once, saves, and writes one word of MomentResult into kMomentResult, which the app takes away.
#pragma once

namespace aa_cluster {

static const char* const kMomentRequest = "/tmp/aa-moment.request";
static const char* const kMomentResult = "/tmp/aa-moment.result";
enum MomentResult { MomentSaved = 0, MomentNoStick, MomentFull, MomentNotWritten, MomentResults };
inline const char* moment_result_name(int r) {
    static const char* const kNames[] = {"saved", "no-stick", "full", "not-written"};
    return kNames[r >= 0 && r < MomentResults ? r : int(MomentNotWritten)];
}
enum { MomentGiveUpMs = 20000 };   // the app: nobody answered (Android Auto was not connected since the start)

} // namespace aa_cluster
