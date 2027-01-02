// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// "Save this moment" (iDrive: Settings > HUD > Debug): everything that made the HUD's picture, in one folder on the USB stick,
//   aa-moments/NNNN-YYYYMMDD-HHMMSS/moment.json, map.png (the phone's map, 800x480), hud.png (the HUD's own picture)
// for tools/hud-tester, which draws it again. nbt-aad keeps the last messages in RAM all the time, a few of each kind, so
// what led to the moment is there too although the press comes later. The folder shows where the car was: it goes to the
// stick only, never into a log or over the network, and nothing of it is kept in RAM after a restart.
// Host test: test_moment.cpp.
#pragma once
#include "hud_options.hpp"
#include "moment_files.hpp"
#include "nav_vector.hpp"
#include "raw_frame_saver.hpp"

namespace aa_cluster {

enum { MomentMaxFolders = 100 };   // on the stick, about 1.3 MB each; nothing is deleted

// The last Count messages; the bytes past Size are cut, the message's own size is kept.
template <unsigned Count, unsigned Size>
class MomentHistory {
public:
    struct Entry { uint32_t at; uint16_t id, kept; unsigned size; uint8_t bytes[Size]; };
    MomentHistory() : used_(0), next_(0) {}
    void add(unsigned id, const void* bytes, size_t size, uint32_t now) {
        Entry& e = entry_[next_];
        e.at = now;
        e.id = uint16_t(id);
        e.size = unsigned(size);
        e.kept = uint16_t(size < Size ? size : size_t(Size));
        if (e.kept) memcpy(e.bytes, bytes, e.kept);
        next_ = (next_ + 1) % Count;
        if (used_ < Count) ++used_;
    }
    unsigned count() const { return used_; }
    const Entry& oldest(unsigned i) const { return entry_[(next_ + Count - used_ + i) % Count]; }   // 0 = the oldest

private:
    Entry entry_[Count];
    unsigned used_, next_;
};

struct Moment {
    MomentHistory<4, 2048> steps;       // 0x8006, 0x8004: a message each step
    MomentHistory<20, 512> positions;   // 0x8007: about one a second
    MomentHistory<4, 64> states;        // 0x8003 and what else comes on the channel
    MomentHistory<10, 512> alerts;      // the phone's datagrams, understood ones only
    uint8_t packet[MaxNavPayload];      // the last NavVector for the player
    unsigned packet_size;
    uint32_t packet_at;
    int speed_cms, gear;                // -1 not known; gear: 0 not known, 1 in P, 2 another
    char picture[24];                   // who has the picture (picture_priority.hpp)
    bool beta;

    Moment() : packet_size(0), packet_at(0), speed_cms(-1), gear(0), beta(false) { picture[0] = 0; }
    void message(unsigned id, const void* bytes, size_t size, uint32_t now) {
        if (id == 0x8006 || id == 0x8004) steps.add(id, bytes, size, now);
        else if (id == 0x8007) positions.add(id, bytes, size, now);
        else states.add(id, bytes, size, now);
    }
    void sent(const uint8_t* bytes, unsigned size, uint32_t now) {
        packet_size = size <= sizeof(packet) ? size : 0;
        memcpy(packet, bytes, packet_size);
        packet_at = now;
    }
};

// A JSON text; bytes from 0x80 on as they are (the texts are UTF-8).
inline void moment_text(FILE* f, const char* s, size_t n) {
    fputc('"', f);
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
        else if (c < 0x20 || c == 0x7f) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
}
inline void moment_hex(FILE* f, const uint8_t* p, unsigned n) {
    fputc('"', f);
    for (unsigned i = 0; i < n; ++i) fprintf(f, "%02x", p[i]);
    fputc('"', f);
}
template <unsigned Count, unsigned Size>
void moment_messages(FILE* f, const MomentHistory<Count, Size>& h, uint32_t now, bool& first) {
    for (unsigned i = 0; i < h.count(); ++i) {
        const typename MomentHistory<Count, Size>::Entry& e = h.oldest(i);
        fprintf(f, "%s\n  {\"id\": \"%04x\", \"age_ms\": %u, \"bytes\": %u, \"hex\": ", first ? "" : ",", unsigned(e.id), unsigned(now - e.at), e.size);
        moment_hex(f, e.bytes, e.kept);
        fputc('}', f);
        first = false;
    }
}

// conf, menu: hud-vector.conf and hud-menu.conf as they are now.
inline bool moment_json(FILE* f, const Moment& m, uint32_t now, const char* when, bool polish, const char* conf, const char* menu) {
    fprintf(f, "{\"v\": 1,\n\"time\": \"%s\",\n\"picture\": \"%s\",\n\"beta\": %s,\n\"polish\": %s,\n\"speed_kmh\": ", when, m.picture,
            m.beta ? "true" : "false", polish ? "true" : "false");
    if (m.speed_cms < 0) fputs("null", f);
    else fprintf(f, "%d", (m.speed_cms * 36 + 500) / 1000);
    fprintf(f, ",\n\"in_park\": %s,\n\"hud_packet\": ", m.gear == 1 ? "true" : m.gear ? "false" : "null");
    if (m.packet_size) {
        fprintf(f, "{\"age_ms\": %u, \"hex\": ", unsigned(now - m.packet_at));
        moment_hex(f, m.packet, m.packet_size);
        fputc('}', f);
    } else fputs("null", f);
    bool first = true;
    fputs(",\n\"nav\": [", f);
    moment_messages(f, m.steps, now, first);
    moment_messages(f, m.positions, now, first);
    moment_messages(f, m.states, now, first);
    fputs("],\n\"alerts\": [", f);
    for (unsigned i = 0; i < m.alerts.count(); ++i) {
        fprintf(f, "%s\n  {\"age_ms\": %u, \"text\": ", i ? "," : "", unsigned(now - m.alerts.oldest(i).at));
        moment_text(f, (const char*)m.alerts.oldest(i).bytes, m.alerts.oldest(i).kept);
        fputc('}', f);
    }
    fputs("],\n\"conf\": ", f);
    moment_text(f, conf, strlen(conf));
    fputs(",\n\"menu\": ", f);
    moment_text(f, menu, strlen(menu));
    fputs("}\n", f);
    return !ferror(f);
}

// Folders in dir (unfinished ones too) and the highest number used.
inline void moment_count(const char* dir, unsigned& folders, unsigned& highest) {
    folders = highest = 0;
    DIR* d = opendir(dir);
    if (!d) return;
    while (struct dirent* e = readdir(d)) {
        const unsigned number = unsigned(strtoul(e->d_name, 0, 10));
        if (!number) continue;
        ++folders;
        if (number > highest) highest = number;
    }
    closedir(d);
}

// The HUD's picture, asked of the player (HudPictureRequest). It appears under its name only when it is complete.
inline bool moment_hud_wait(const char* to) {
    bool got = false;
    for (unsigned waited = 0; !got && waited < 1500; waited += 50) {
        got = access(AA_HUD_PICTURE_PNG, F_OK) == 0;
        if (!got) usleep(50000);
    }
    unlink(AA_HUD_PICTURE_REQUEST);   // nobody took it
    if (!got) return false;
    const bool ok = frame_copy(AA_HUD_PICTURE_PNG, to);
    unlink(AA_HUD_PICTURE_PNG);
    return ok;
}

// The saver thread. The messages first, so that a stick pulled early still has them; a picture the player does not give
// (no map on the way, no HUD picture yet) is left out. Under a temporary name until it is all there.
inline MomentResult moment_save(const Moment& m, uint32_t now, bool polish, const char* conf, const char* menu, char* name, size_t name_size,
                                bool& map, bool& hud, const char* root = "/mnt") {
    map = hud = false;
    char stick[128], dir[160], part[224], path[256], when[32] = "00000000-000000";
    if (!nbt::usblog::findStick(stick, sizeof(stick), root)) return MomentNoStick;
    unlink(AA_HUD_PICTURE_PNG);
    const int asked = ::open(AA_HUD_PICTURE_REQUEST, O_WRONLY | O_CREAT | O_TRUNC, 0644);   // now: writing may take a while
    if (asked >= 0) ::close(asked);
    snprintf(dir, sizeof(dir), "%s/aa-moments", stick);
    mkdir(dir, 0777);
    unsigned folders, highest;
    moment_count(dir, folders, highest);
    if (folders >= MomentMaxFolders) { unlink(AA_HUD_PICTURE_REQUEST); return MomentFull; }
    const time_t clock = time(0);
    struct tm local;
    if (localtime_r(&clock, &local)) strftime(when, sizeof(when), "%Y%m%d-%H%M%S", &local);
    snprintf(name, name_size, "%04u-%s", highest + 1, when);
    snprintf(part, sizeof(part), "%s/%s.part", dir, name);
    bool ok = mkdir(part, 0777) == 0;
    if (ok) {
        snprintf(path, sizeof(path), "%s/moment.json", part);
        FILE* f = fopen(path, "w");
        ok = f && moment_json(f, m, now, when, polish, conf, menu);
        if (f && fclose(f)) ok = false;
    }
    if (ok) {
        if (frame_request()) {
            snprintf(path, sizeof(path), "%s/map.png", part);
            map = frame_copy(AA_RAW_FRAME_PNG, path);
            unlink(AA_RAW_FRAME_PNG);
        }
        snprintf(path, sizeof(path), "%s/hud.png", part);
        hud = moment_hud_wait(path);
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        ok = rename(part, path) == 0;
    } else {
        unlink(AA_HUD_PICTURE_REQUEST);
        snprintf(path, sizeof(path), "%s/moment.json", part);
        unlink(path);
        rmdir(part);
    }
    return ok ? MomentSaved : MomentNotWritten;
}

} // namespace aa_cluster
