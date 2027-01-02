// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// nbt-aad's side of the HUD on command (hud_remote.hpp): takes the command file, says in the status file what became of
// it, and gives the cluster worker (bridge.cpp) the packets for the player. Used by that thread only.
// tests/cluster_video/test_hud_remote.cpp.
#pragma once
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "demo/gate.hpp"
#include "hud_options_file.hpp"
#include "hud_remote.hpp"

namespace aa_cluster {
namespace remote {

struct RemoteNow {
    bool on;            // Settings > HUD > Debug > Tests
    bool picture;       // the HUD shows our picture and nothing ranks above it
    bool demo;          // the HUD demo has it
    bool navigation;    // a maneuver, alert or idle page of ours is up: look keys alone change that one
    demo::CarStands car;
    RemoteNow() : on(false), picture(false), demo(false), navigation(false) { car.park = -1; car.speed_heard = car.speed_fresh = false; car.speed_cms = 0; }
};

class RemoteFeed {
public:
    enum { LookMs = 200, AliveMs = 1000, StaleS = 10, BmwTries = 3 };

    RemoteFeed(const char* file, const char* status)
        : file_(file), status_(status), up_(false), ended_(false), covered_(false), own_(false), image_sent_(false), looked_(0), since_(0), alive_(0), bmw_at_(0),
          bmw_tries_(0) { said_[0] = bmw_said_[0] = 0; }
    // One left from before this start does not count.
    void start() { unlink(file_); unlink(status_); }

    bool up() const { return up_; }
    // Whatever has the picture waits.
    bool covers() const { return up_ && own_; }
    // The player starts anew: it knows nothing of what was sent.
    void resend() {
        page_.clear();
        image_sent_ = covered_ = ended_ = false;
        bmw_.clear();
        bmw_tries_ = 0;
        alive_ = 0;
    }

    // Often. True once it does not cover the picture any more: what waited must be sent again.
    bool look(const RemoteNow& n, uint32_t now) {
        const bool covered = covers();
        if (uint32_t(now - looked_) >= LookMs) {
            looked_ = now;
            take(n, now);
        }
        if (up_) {
            const char* const why = refusal(n);
            if (why) end(why);
            else if (uint32_t(now - since_) >= command_.seconds * 1000u) end("the time is over");
        }
        own_ = up_ && (command_.page || command_.image[0] || (command_.looks && !n.navigation));
        return covered && !covers();
    }

    // The look keys on our real page (P only, as everything here).
    void style(const hud::HudProfile& look_now, NavStyle& out) const {
        if (!up_ || own_ || !command_.looks) return;
        const uint8_t text = out.text;
        NavVectorFields f;
        command_.fields(look_now, f);
        out = f.style;
        out.text = uint8_t((out.text & ~TextVideoIcon) | (text & TextVideoIcon));
        if (text & TextVideoIcon) out.text |= uint8_t(text & TextRingPhone);
    }

    // The next Remote packet for the player; false: nothing more now. Only while the player runs the current epoch.
    bool next(const hud::HudProfile& look_now, uint32_t now, Bytes& out) {
        if (!up_) {
            if (!ended_) return false;
            ended_ = false;
            remote_header(out, RemoteEnd);
            alive_ = now;
            return true;
        }
        if (own_ && command_.image[0]) {
            if (!image_sent_) {
                remote_header(out, RemoteImage);
                out.insert(out.end(), image_.begin(), image_.end());
                image_sent_ = covered_ = true;
                page_.clear();
                return sent(now);
            }
        } else if (own_) {
            NavVectorFields f;
            command_.fields(look_now, f);
            if (!command_.page) f.idle_view = IdleQuiet;
            Bytes page(MaxNavPayload);
            const unsigned length = nav_vector_payload(&page[0], unsigned(page.size()), f);
            page.resize(length);
            if (length && page != page_) {
                page_ = page;
                remote_header(out, RemotePage);
                out.insert(out.end(), page.begin(), page.end());
                covered_ = true;
                image_sent_ = false;
                return sent(now);
            }
        } else if (covered_) {
            covered_ = image_sent_ = false;
            page_.clear();
            remote_header(out, RemoteUncover);
            return sent(now);
        }
        // Nothing for the cluster's graph until a command names it once; then also `bmw = off` goes there.
        if (command_.bmw || !bmw_.empty()) {
            Bytes b;
            if (bmw_payload(command_, b) && b != bmw_) {
                bmw_ = b;
                bmw_tries_ = 0;
                bmw_at_ = now;
                out = b;
                return sent(now);
            }
            if (bmw_tries_ && bmw_tries_ < BmwTries && uint32_t(now - bmw_at_) >= 1000) {   // refused
                bmw_at_ = now;
                out = bmw_;
                return sent(now);
            }
        }
        if (uint32_t(now - alive_) < AliveMs) return false;
        remote_header(out, RemoteAlive);
        return sent(now);
    }

    // What the player said about the last RemoteBmw.
    void bmw_answer(bool taken) {
        if (!up_) return;
        bmw_tries_ = taken ? 0 : bmw_tries_ + 1;
        snprintf(bmw_said_, sizeof(bmw_said_), "; the car %s BMW's part", taken ? "took" : "refused");
        say_up();
    }
    const char* said() const { return said_; }

private:
    static const char* refusal(const RemoteNow& n) {
        return !n.on ? "switch it on first: Settings > HUD > Debug > Tests > HUD control over SSH"
               : !n.car.yes() ? "the car moves, is not in P, or nothing is known about gear and speed"
               : n.demo ? "the HUD demo runs"
               : !n.picture ? "the HUD does not show our picture (Android Auto connected? HUD selected?)" : 0;
    }
    bool sent(uint32_t now) { alive_ = now; return true; }
    void say(const char* what, const char* why) {
        char line[240];
        snprintf(line, sizeof(line), "%s%s", what, why);
        if (strcmp(line, said_)) printf("[AA cluster] HUD on command: %s\n", line);
        snprintf(said_, sizeof(said_), "%s", line);
        FILE* f = fopen(status_, "w");
        if (!f) return;
        fprintf(f, "%s\n", line);
        fclose(f);
    }
    void say_up() {
        char what[160];
        snprintf(what, sizeof(what), "for %u s:%s%s%s%s", command_.seconds,
                 command_.image[0] ? " image" : command_.page ? " page" : command_.looks ? " look" : "",
                 command_.bmw ? " bmw" : "", command_.hide ? " (our picture hidden)" : "", bmw_said_);
        say("on ", what);
    }
    void end(const char* why) {
        up_ = false;
        ended_ = true;
        command_.clear();
        page_.clear();
        bmw_.clear();
        image_sent_ = covered_ = false;
        bmw_tries_ = 0;
        bmw_said_[0] = 0;
        say("off: ", why);
    }
    void take(const RemoteNow& n, uint32_t now) {
        struct stat st;
        if (stat(file_, &st) != 0 || !S_ISREG(st.st_mode)) return;
        const long age = long(time(0) - st.st_mtime);
        static char text[RemoteMaxText + 2];
        const size_t length = hud::read_text(file_, text, sizeof(text));
        if (!length && age < StaleS && age > -StaleS) return;   // being written
        unlink(file_);
        if (age >= StaleS || age <= -StaleS) return;            // nobody waits for it any more
        if (length > RemoteMaxText) { say("error: ", "too long"); return; }
        if (const char* why = refusal(n)) {
            if (up_) end(why);
            else say("refused: ", why);
            return;
        }
        RemoteCommand next(command_);
        const RemoteCommand::Result result = next.read(text);
        if (result == RemoteCommand::Bad) { say("error: ", next.error); return; }   // what is up stays
        if (result == RemoteCommand::Off || (next.nothing() && !up_)) {
            if (up_) end("asked to stop");
            else say("off: ", result == RemoteCommand::Off ? "nothing was up" : "nothing to show");
            return;
        }
        if (next.image[0]) {
            Bytes image;
            if (!read_image(next.image, image)) { say("error: ", "image not there, or larger than 256 KB"); return; }
            image_.swap(image);
            image_sent_ = false;      // the same name can hold another picture
        }
        if (!next.bmw) bmw_said_[0] = 0;
        command_ = next;
        up_ = true;
        ended_ = false;
        since_ = now;
        bmw_tries_ = 0;
        say_up();
    }
    static bool read_image(const char* path, Bytes& out) {
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > RemoteMaxImage) return false;
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        out.resize(size_t(st.st_size));
        const bool ok = fread(&out[0], 1, out.size(), f) == out.size();
        fclose(f);
        return ok;
    }

    const char *file_, *status_;
    RemoteCommand command_;
    bool up_, ended_, covered_, own_, image_sent_;
    uint32_t looked_, since_, alive_, bmw_at_;
    unsigned bmw_tries_;
    Bytes page_, image_, bmw_;   // what the player has, and the image's bytes
    char said_[240], bmw_said_[48];
};

}  // namespace remote
}  // namespace aa_cluster
