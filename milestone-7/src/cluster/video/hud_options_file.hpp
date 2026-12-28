// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// hud-vector.conf (hud_options.hpp) as nbt-aad sees it now: <data dir>/hud-vector.conf, else <app dir>/hud-vector.conf,
// parsed again only when its size or time or the iDrive language (the default of `lang`) changes, checked at most once
// a second. The iDrive menu's hud-menu.conf (hud_menu.hpp) goes on top; it is short and compared as a whole, since two
// quick presses can leave its size and time the same. Shared by the cluster video worker (bridge.cpp: the style of every NavVector packet) and the temperature
// reader (engine_temps_observer.hpp), so it takes a lock. nbt-aad only (nbt_paths.hpp).
#pragma once
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include "hud_menu.hpp"
#include "hud_options.hpp"
#include "hud_settings.hpp"
#include "../../idrive_language.hpp"   // by path: the iDrive app builds without -Isrc
#include "../../nbt_paths.hpp"

namespace aa_cluster {
namespace hud {

// The HUD beta: NBT_KOMBI_HUD_BETA in nbt-aad.env, else iDrive's Cluster panel > HUD view.
inline bool beta_setting() {
    const char* e = getenv("NBT_KOMBI_HUD_BETA");
    return e && *e ? env_on("NBT_KOMBI_HUD_BETA") : nbt::flagSet(kHudBetaFlag);
}

static const char* const kHudOptionsName = "hud-vector.conf";

// The start of a text file, terminated; returns its length, 0 = none.
inline size_t read_text(const char* path, char* out, size_t size) {
    FILE* f = fopen(path, "r");
    const size_t n = f ? fread(out, 1, size - 1, f) : 0;
    if (f) fclose(f);
    out[n] = 0;
    return n;
}

struct HudOptionsCache {
    pthread_mutex_t mu;
    HudOptions options;
    bool loaded;            // options hold a parse (of the file, or the defaults without one)
    char path[160];         // the file read last ("" = none)
    time_t mtime;
    off_t size;
    char menu[HudMaxMenu + 1];   // the iDrive menu's file at that parse
    bool polish;            // nbt::idrivePolish() at that parse
    time_t checked;         // the second it was last looked at
    unsigned generation;    // counts re-reads
};
inline HudOptionsCache& hud_options_cache() {
    static HudOptionsCache c = {PTHREAD_MUTEX_INITIALIZER, HudOptions(), false, "", 0, 0, "", false, 0, 0};
    return c;
}

// The current options, copied to out. *generation (optional) changes whenever the file was read again, so the caller
// can log what changed.
inline void hud_options_now(HudOptions& out, unsigned* generation = 0) {
    HudOptionsCache& c = hud_options_cache();
    pthread_mutex_lock(&c.mu);
    const time_t now = time(0);
    if (!c.loaded || now != c.checked) {
        c.checked = now;
        const nbt::FilePath data = nbt::dataFile(kHudOptionsName), app = nbt::appFile(kHudOptionsName);
        struct stat st;
        const char* path = stat(data.c_str(), &st) == 0 ? data.c_str() : stat(app.c_str(), &st) == 0 ? app.c_str() : 0;
        const bool polish = nbt::idrivePolish();
        char menu[HudMaxMenu + 1];
        const size_t menu_len = read_text(nbt::dataFile(kHudMenuName).c_str(), menu, sizeof(menu));
        const bool same = c.loaded && polish == c.polish && !strcmp(menu, c.menu) &&
                          (path ? !strcmp(path, c.path) && st.st_mtime == c.mtime && st.st_size == c.size : !c.path[0]);
        if (!same) {
            hud_options_reset(c.options, idle_distance_m(), background_alpha());
            hud_layout(c.options.base.style, LayoutLarge);
            if (polish) c.options.base.style.text |= TextPolish;
            c.polish = polish;
            snprintf(c.path, sizeof(c.path), "%s", path ? path : "");
            c.mtime = path ? st.st_mtime : 0;
            c.size = path ? st.st_size : 0;
            memcpy(c.menu, menu, sizeof(c.menu));
            static char text[HudMaxConfig + 2];   // one byte more than allowed, so that a longer file is noticed
            const size_t n = path ? read_text(path, text, sizeof(text)) : 0;
            hud_options_parse(c.options, text, n, menu, menu_len);
            c.loaded = true;
            ++c.generation;
        }
    }
    out = c.options;
    if (generation) *generation = c.generation;
    pthread_mutex_unlock(&c.mu);
}

// The file read last, "" for none (for the log).
inline void hud_options_path(char* out, size_t size) {
    HudOptionsCache& c = hud_options_cache();
    pthread_mutex_lock(&c.mu);
    snprintf(out, size, "%s", c.path);
    pthread_mutex_unlock(&c.mu);
}

// The temperature reader is needed for the cruise card too, not only for the temperatures page.
inline bool cruise_wants_temps() {
    static HudOptions o;   // the temperature reader's thread only
    hud_options_now(o);
    return hud_wants_temps(o, vector_setting(), beta_setting());
}

} // namespace hud
} // namespace aa_cluster
