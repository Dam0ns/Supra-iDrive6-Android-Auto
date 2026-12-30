// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_REGENERATION_HPP
#define CAR_REGENERATION_HPP

// Is the particulate filter still being burned clean, and has it finished? The engine's own flags start it, but they
// may go out long before the end: on a G31 on 30.12.2026 after 4.5 minutes, while the soot went on falling from 24.9 to
// 16.7 g in the next 5 with 536 to 674 C before the filter. So once the flags have been seen in this drive, it goes on
// for as long as the exhaust is hot and the soot falls. Soot and heat alone never start it.
// Finished: the engine's counter "km since the last regeneration" has started again. Only that says so; when the burning
// just stops (a jam, a short trip), nothing does. On that drive it went from 632 to 2 km at 7.9 g.
//
// Pure: tests/test_car_data.cpp.

#include <stdint.h>

namespace nbt {
namespace car {

class Regeneration {
public:
    enum { kFellCentigrams = 50, kFallMs = 90000, kCoolMs = 45000, kHotTenths = 4500 };
    enum { kNewMetres = 5000, kMaxMetres = 5000000 };
    enum { kNone = -1 };
    Regeneration() { reset(); }

    void reset() {                                                   // a new drive
        burning_ = seen_ = done_ = false;
        restarted_ = 0;
        mark_ = metres_ = kNone;
        fellAt_ = hotAt_ = doneAt_ = 0;
    }
    // One answer of the engine. flag: its own word, 1, 0 or -1 not known; egt in tenths of a degree C (kNone or below 0 =
    // not known), soot in centigrams, metres since the last one, kNone = not known.
    void take(int flag, int egt, int soot, int32_t metres, uint32_t now) {
        if (flag == 1 && !burning_) {
            burning_ = seen_ = true;
            done_ = false;
            mark_ = kNone;
            fellAt_ = hotAt_ = now;
        }
        if (egt >= kHotTenths) hotAt_ = now;
        if (soot >= 0) {
            if (mark_ == kNone || soot > mark_ + kFellCentigrams) mark_ = soot;   // the first, or it is filling up again
            else if (soot <= mark_ - kFellCentigrams) { mark_ = soot; fellAt_ = now; }
        }
        count(metres);
        if (flag == 1) return;                                       // its word for "still burning" goes before the counter
        if (restarted_ >= 2) {
            burning_ = seen_ = false;
            restarted_ = 0;
            done_ = true;
            doneAt_ = now;
        } else if (burning_ && (soot < 0 || uint32_t(now - fellAt_) >= kFallMs || uint32_t(now - hotAt_) >= kCoolMs))
            burning_ = false;
    }
    bool burning() const { return burning_; }
    // Worth asking often: also when the counter has started again and one more answer has to say the same.
    bool soon() const { return burning_ || (seen_ && restarted_); }
    bool done() const { return done_; }
    uint32_t doneFor(uint32_t now) const { return now - doneAt_; }

private:
    // The counter fell from far to nearly nothing, in two answers in a row: one odd answer must not say "switch off now".
    void count(int32_t metres) {
        if (metres < 0 || metres > kMaxMetres || restarted_ >= 2) return;
        if (seen_ && metres < kNewMetres && metres_ >= 2 * kNewMetres) {
            if (++restarted_ < 2) return;                            // metres_ stays: the next answer is compared with it too
        } else restarted_ = 0;
        metres_ = metres;
    }
    bool burning_, seen_, done_;
    int restarted_;                                                  // answers in a row; 2 = it is so
    int mark_;
    int32_t metres_;
    uint32_t fellAt_, hotAt_, doneAt_;
};

} // namespace car
} // namespace nbt

#endif
