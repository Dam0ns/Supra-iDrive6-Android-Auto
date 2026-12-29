// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The phone's lanes in the HUD's own lane row, below its orange line, instead of in our picture (lanes_bmw = on, off by
// default). Seen in a parked G31 (2026-12-27): the car draws that row from the guidance graph that carries our picture,
// while its arrow and distance would cover the picture, so those stay empty. It draws one arrow a lane: of several
// directions the one to take, else the first (nav_msg.hpp kombiLanes).
// The car asks on every route position whether its lanes are to be shown. On the road of 2026-12-27 it took the lanes, but
// Damian had no use of them; the position went out only once, with the lanes. Now it is repeated while they are up. Whether
// that was the cause is not known: until the row is proven on the road, our own one stays in the picture as well (bridge.cpp).
// Our own row comes back when the lanes have no such arrows or are too many, and when the car refuses them.
// The packets are RemoteBmw (protocol.hpp): the player takes the row away by itself when nbt-aad goes silent.
// The cluster worker's thread only. tests/cluster_video/test_hud_remote.cpp.
#pragma once
#include "hud_remote.hpp"

namespace aa_cluster {
namespace remote {

class BmwLanes {
public:
    enum { AliveMs = 1000, FeedMs = 1000, FeedTries = 3, GapMs = 300, RetryMs = 1000, Tries = 3, AnswerMs = 5000, BadSets = 2,
           MostLanes = 6 };   // six reach nearly to the end of the line (photo); more was not tried

    BmwLanes() : raw_count_(0), raw_known_(false) { resend(); }
    // The player starts anew: its graph has no lanes.
    void resend() {
        shown_.clear();
        sent_.clear();
        up_ = failed_ = waiting_ = feeding_ = false;
        tries_ = bad_ = feed_bad_ = 0;
        sent_at_ = alive_ = 0;
    }

    // The HUD demo starts: its picture has the HUD to itself. True: out takes the row away in the player, which does not
    // hear of it again while the demo plays. Afterwards take() sends the lanes anew, whole.
    bool drop(Bytes& out) {
        const bool was_up = up_;
        const unsigned bad = bad_;
        none();
        resend();
        bad_ = bad;
        if (was_up) remote_header(out, RemoteEnd);
        return was_up;
    }

    // Before a page is sent: these are its lanes. True: the car's row has them, leave them out of the picture.
    bool take(const NavVectorFields& f) {
        // Asked in every round of the worker: the same lanes as the last time need no more than this.
        if (raw_known_ && f.lanes == raw_count_ && !memcmp(f.lane, raw_, sizeof(raw_))) return !wanted_.empty() && !failed_;
        raw_known_ = true;
        raw_count_ = f.lanes;
        memcpy(raw_, f.lane, sizeof(raw_));
        RemoteCommand c;
        c.bmw_lanes.lanes = f.lanes;
        memcpy(c.bmw_lanes.lane, f.lane, sizeof(f.lane));
        nbt::kombinav::KombiLanes lanes;
        if (!f.lanes || f.lanes > MostLanes || !c.kombi_lanes(lanes)) lanes.clear();
        if (!(lanes == wanted_)) {
            wanted_ = lanes;
            command_ = c;
            failed_ = bad_ >= BadSets;   // a car that takes none of them is not asked at every junction
            tries_ = 0;
        }
        return !wanted_.empty() && !failed_;
    }
    // No page with lanes: no route, another picture, the switch is off.
    void none() {
        raw_known_ = false;
        if (wanted_.empty()) return;
        wanted_.clear();
        failed_ = false;
        tries_ = 0;
    }
    bool up() const { return up_; }

    // Often, after take() or none(): the next packet for the player. False: nothing now.
    bool next(uint32_t now, Bytes& out) {
        if (waiting_ && uint32_t(now - sent_at_) >= AnswerMs) answer(false);
        const nbt::kombinav::KombiLanes& target = failed_ ? none_ : wanted_;
        const bool same = target == shown_;
        if (!waiting_ && !same && (!tries_ || uint32_t(now - sent_at_) >= RetryMs) && (!up_ || uint32_t(now - sent_at_) >= GapMs)) {
            RemoteCommand c;
            if (!target.empty()) c = command_;
            c.bmw = true;
            if (!bmw_payload(c, out)) {
                if (target.empty()) shown_.clear();
                else failed_ = true;
                return false;
            }
            sent_ = target;
            up_ = waiting_ = true;
            sent_at_ = alive_ = now;
            return true;
        }
        if (!up_ || waiting_) return alive(now, out);
        if (same && !target.empty() && uint32_t(now - sent_at_) >= FeedMs) {
            RemoteCommand c = command_;
            c.bmw = true;
            if (bmw_payload(c, out) && bmw_position_only(out)) {
                waiting_ = feeding_ = true;
                sent_at_ = alive_ = now;
                return true;
            }
        }
        if (target.empty() && same) {      // the row is gone: nothing to keep up any more
            up_ = false;
            remote_header(out, RemoteEnd);
            return true;
        }
        return alive(now, out);
    }

    // What the player said about it.
    void answer(bool taken) {
        if (!waiting_) return;
        waiting_ = false;
        if (feeding_) {
            feeding_ = false;
            feed_bad_ = taken ? 0 : feed_bad_ + 1;
            if (feed_bad_ < FeedTries) return;
            printf("[AA cluster] lanes in the car's own row: position refused, the lanes once more\n");
            feed_bad_ = 0;
            shown_.clear();
            return;
        }
        if (taken) {
            shown_ = sent_;
            tries_ = 0;
            if (!sent_.empty()) bad_ = 0;
            printf("[AA cluster] lanes in the car's own row: %s\n", nbt::kombinav::describeLanes(shown_).c_str());
            return;
        }
        ++tries_;
        if (tries_ < Tries) return;
        printf("[AA cluster] lanes in the car's own row: refused (%s)\n", nbt::kombinav::describeLanes(sent_).c_str());
        tries_ = 0;
        if (sent_.empty()) shown_.clear();   // ending it makes the player try once more by itself
        else ++bad_, failed_ = true;         // our own row shows them; what the car still has is taken away
    }

private:
    bool alive(uint32_t now, Bytes& out) {
        if (!up_ || uint32_t(now - alive_) < AliveMs) return false;
        alive_ = now;
        remote_header(out, RemoteAlive);
        return true;
    }
    NavLane raw_[NavMaxLanes];      // the lanes take() saw last
    unsigned raw_count_;
    bool raw_known_;
    RemoteCommand command_;
    nbt::kombinav::KombiLanes wanted_, sent_, shown_, none_;   // what the page has, what was sent last, what the car took
    bool up_, failed_, waiting_, feeding_;   // feeding_: what is waited for is only a position
    unsigned tries_, bad_, feed_bad_;
    uint32_t sent_at_, alive_;
};

}  // namespace remote
}  // namespace aa_cluster
