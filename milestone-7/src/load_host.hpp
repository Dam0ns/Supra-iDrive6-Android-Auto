// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// nbt-aad's side of the load figures (docs/load.md), on one thread of its own below the priority of everything else:
//   the meter   every 10 s how busy the head unit is, once a minute three lines in the log with who it was
//               (<data dir>/no-load-log = off)
//   the test    asked for in Settings > HUD > Debug > Tests: starts `kombi-player --load-test`, in P only, and stops it when the car
//               moves, when it takes too long or when nbt-aad ends
//   the link    linkTick(): the Wi-Fi's counters, and the notes about a session that ended (link_recorder.hpp)
// Tests: tests/test_load.cpp.
#pragma once
#include <pthread.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "car/car_data_files.hpp"
#include "cluster/video/process.hpp"
#include "cluster/video/service_log.hpp"
#include "load_files.hpp"
#include "load_probe.hpp"
#include "link_probe.hpp"
#include "nbt_paths.hpp"

namespace nbt {
namespace load {

class LoadTestRun {
public:
    enum { GiveUpMs = 180000, KillMs = 4000, LeastFreeMb = 48 };
    LoadTestRun() : log_("[Load]"), pid_(-1), since_(0), stopping_(0), why_(LoadIdle) {}
    ~LoadTestRun() { stop(); }
    bool running() const { return pid_ > 0; }
    pid_t pid() const { return pid_; }        // -1 = no test runs

    // Once a second. stands: the car is in P. free_mb: -1 = not known.
    void tick(const char* program, const char* result, bool stands, int free_mb, uint32_t now) {
        if (access(kLoadRequest, F_OK) == 0) {
            unlink(kLoadRequest);
            if (!running()) start(program, result, stands, free_mb, now);
        }
        if (!running()) return;
        int status = 0;
        if (waitpid(pid_, &status, WNOHANG) == pid_) {
            pid_ = -1;
            log_.finish();
            unlink(kLoadPicture);             // a killed test leaves it
            const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
            if (!ok) printf("[Load] test ended early (exit %d, signal %d)\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1, WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            say(ok ? LoadDone : why_ != LoadIdle ? why_ : LoadFailed);
            return;
        }
        if (stopping_) {
            if (uint32_t(now - stopping_) >= uint32_t(KillMs)) kill(pid_, SIGKILL);
        } else if (!stands || uint32_t(now - since_) >= uint32_t(GiveUpMs)) {
            why_ = stands ? LoadFailed : LoadStopped;
            printf("[Load] test stopped: %s\n", stands ? "it took too long" : "the car is not in P any more");
            kill(pid_, SIGTERM);
            stopping_ = now | 1u;
        }
    }
    void stop() {
        if (!running()) return;
        kill(pid_, SIGKILL);
        waitpid(pid_, 0, 0);
        pid_ = -1;
        log_.finish();
        unlink(kLoadPicture);
        say(LoadStopped);
    }

private:
    aa_cluster::ServiceLog log_;
    pid_t pid_;
    uint32_t since_, stopping_;
    LoadState why_;
    LoadTestRun(const LoadTestRun&);
    LoadTestRun& operator=(const LoadTestRun&);

    static void say(LoadState s) {
        char text[24];
        car::replaceFile(kLoadState, text, size_t(snprintf(text, sizeof(text), "%s\n", loadStateName(s))));
    }
    void start(const char* program, const char* result, bool stands, int free_mb, uint32_t now) {
        why_ = LoadIdle;
        stopping_ = 0;
        since_ = now;
        if (!stands) { printf("[Load] test not started: the car is not in P\n"); say(LoadNotParked); return; }
        if (free_mb >= 0 && free_mb < LeastFreeMb) { printf("[Load] test not started: only %d MB free\n", free_mb); say(LoadFailed); return; }
        int out[2];
        const int in = open("/dev/null", O_RDONLY);
        if (in < 0 || pipe(out)) { if (in >= 0) close(in); say(LoadFailed); return; }
        for (int i = 0; i < 2; ++i) fcntl(out[i], F_SETFD, FD_CLOEXEC);
        char* argv[] = {const_cast<char*>(program), const_cast<char*>("--load-test"), const_cast<char*>(result), 0};
        pid_ = aa_cluster::spawn_mapped(program, argv, in, out[1], out[1]);
        close(in);
        close(out[1]);
        if (pid_ <= 0) {
            printf("[Load] cannot start %s: %s\n", program, strerror(errno));
            pid_ = -1;
            close(out[0]);
            say(LoadFailed);
            return;
        }
        log_.start(out[0]);
        printf("[Load] test started, pid %ld\n", (long)pid_);
        say(LoadRunning);
    }
};

class LoadHost {
public:
    enum { ShortMs = 10000, FullMs = 60000 };
    // stands: whether the car is in P.
    LoadHost() : stands_(0), started_(false), stop_(false) {}
    void start(bool (*stands)()) {
        if (started_) return;
        stands_ = stands;
        started_ = pthread_create(&thread_, NULL, &LoadHost::threadMain, this) == 0;
        if (!started_) printf("[Load] no thread for the load figures\n");
    }
    void stop() {
        if (!started_) return;
        stop_ = true;
        pthread_join(thread_, NULL);
        started_ = false;
    }

private:
    bool (*stands_)();
    bool started_;
    volatile bool stop_;
    pthread_t thread_;
    LoadTestRun test_;
    LoadHost(const LoadHost&);
    LoadHost& operator=(const LoadHost&);

    static uint32_t ms() { return uint32_t(clockNs(CLOCK_MONOTONIC) / 1000000u); }
    static void* threadMain(void* self) {
        static_cast<LoadHost*>(self)->run();
        return NULL;
    }
    struct ProcessNames {
        bool operator()(int id, char* out, size_t size) {
            processName(id, out, size);
            if (!out[0]) snprintf(out, size, "pid %d", id);
            return true;
        }
    };
    struct ThreadLabels {
        ThreadNames names;
        bool operator()(int id, char* out, size_t size) {
            for (int i = 0; i < names.count; ++i)
                if (names.entry[i].tid == id) { snprintf(out, size, "%s", names.entry[i].name); return true; }
            return false;
        }
    };
    static double shareOf(const std::vector<Share>& s, int pid) {
        for (size_t i = 0; i < s.size(); ++i) if (s[i].id == pid) return s[i].pct;
        return -1;
    }

    void run() {
#ifdef __QNXNTO__
        struct sched_param p;
        memset(&p, 0, sizeof(p));
        p.sched_priority = 8;
        pthread_setschedparam(pthread_self(), SCHED_RR, &p);
#endif
        nameThread("load meter");
        unlink(kLoadRequest);                 // left from before this start
        unlink(kLoadState);
        unlink(kLoadPlayer);
        const FilePath player = appFile("kombi-player"), result = dataFile(kLoadResultName);
        Reading short_, full;
        Minute minute;
        double aa = -1, hud = -1;
        uint32_t short_at = 0, full_at = 0;
        bool known = false, said_off = false;
        int said_error = 0;
        while (!stop_) {
            for (int i = 0; i < 4 && !stop_; ++i) usleep(250000);
            linkTick();
            const uint32_t now = ms();
            test_.tick(player.c_str(), result.c_str(), stands_ && stands_(), short_.free_mb, now);
            const bool off = flagSet("no-load-log");
            if (off) {
                if (!said_off) printf("[Load] load figures off (no-load-log)\n");
                said_off = true;
                known = false;
                continue;
            }
            said_off = false;
            if (known && uint32_t(now - short_at) < uint32_t(ShortMs)) continue;
            const bool whole = !known || uint32_t(now - full_at) >= uint32_t(FullMs);
            const Reading next = readLoad(whole, copyThreadNames());
            if (!next.cpus) return idle();    // not on a head unit
            if (next.free_error != said_error) {
                said_error = next.free_error;
                if (said_error) printf("[Load] free memory not known: stat64(/proc) says %s (%d)\n", strerror(said_error), said_error);
                else printf("[Load] free memory known again\n");
            }
            short_at = now;
            if (!known) {
                known = true;
                full_at = now;
                short_ = full = next;
                minute.clear();
                if (!next.idle_known) printf("[Load] the head unit does not tell its idle time\n");
                continue;
            }
            const double busy = busyBetween(short_, next);
            minute.add(busy, next.free_mb);
            short_ = next;
            if (whole) {
                report(full, next, minute, aa, hud);
                full = next;
                full_at = now;
                minute.clear();
            }
            char text[96];
            const int n = snprintf(text, sizeof(text), "%d|%d|%d|%d|%d\n", tenths(busy), next.free_mb, next.total_mb, tenths(aa), tenths(hud));
            car::replaceFile(kLoadNow, text, size_t(n));
        }
        test_.stop();
        unlink(kLoadNow);
    }
    // Only the test then.
    void idle() {
        const FilePath player = appFile("kombi-player"), result = dataFile(kLoadResultName);
        while (!stop_) {
            for (int i = 0; i < 4 && !stop_; ++i) usleep(250000);
            linkTick();
            test_.tick(player.c_str(), result.c_str(), stands_ && stands_(), -1, ms());
        }
        test_.stop();
    }
    static int tenths(double pct) { return pct < 0 ? -1 : int(pct * 10 + 0.5); }

    void report(const Reading& a, const Reading& b, const Minute& m, double& aa, double& hud) {
        const uint64_t wall = b.at_ns - a.at_ns;
        const std::vector<Share> who = sharesBetween(a.process, b.process, wall, b.cpus);
        char list[400];
        ProcessNames names;
        sharesText(who, names, 8, list, sizeof(list));
        const int self = int(getpid());
        aa = shareOf(who, self);
        hud = 0;
        double hud_mb = 0;
        for (size_t i = 0; i < b.process.size(); ++i) {   // the player and its supervisor, not the load test
            if (b.process[i].id == int(test_.pid())) continue;
            char name[48];
            processName(b.process[i].id, name, sizeof(name));
            if (strcmp(name, "kombi-player")) continue;
            const double pct = shareOf(who, b.process[i].id), mb = processMemoryMb(b.process[i].id);
            if (pct > 0) hud += pct;
            if (mb > 0) hud_mb += mb;
        }
        printf("[Load] head unit %.1f %% busy in %u s (busiest 10 s: %.1f %%), %u cores, memory free %d of %d MB (least %d)%s\n",
               busyBetween(a, b), unsigned(wall / 1000000000u), m.most(), b.cpus, b.free_mb, b.total_mb, m.least_mb(), test_.running() ? ", the load test runs" : "");
        printf("[Load] ours: nbt-aad %.1f %% (%.1f MB), kombi-player %.1f %% (%.1f MB); all: %s\n", aa, processMemoryMb(self), hud, hud_mb, list);
        ThreadLabels labels;
        labels.names = copyThreadNames();
        sharesText(sharesBetween(a.thread, b.thread, wall, b.cpus), labels, 12, list, sizeof(list));
        printf("[Load] nbt-aad's threads: %s\n", list);
    }
};

} // namespace load
} // namespace nbt
