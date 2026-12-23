// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_HOST_HPP
#define CAR_CAR_DATA_HOST_HPP

// nbt-aad's side of the car data reader: starts the program while its setting is on (or the menu asks for a probe) and
// says every 2 s whether it may ask now, from the gear and the speed nbt-aad knows anyway. It asks the car nothing itself.
// Off by default: without the flag this looks for two files every 2 s and does nothing else.

#include "car/car_data_files.hpp"
#include "car/car_data_schedule.hpp"
#include "car/car_status.hpp"
#include "cluster/video/process.hpp"
#include "cluster/video/service_log.hpp"
#include "nbt_paths.hpp"

#include <pthread.h>
#include <sys/wait.h>

namespace nbt {
namespace car {

class CarDataHost {
public:
    enum { kTickMs = 2000, kRestartMs = 60000 };
    CarDataHost() : log_("[CarData]"), pid_(-1), input_(-1), started_(false), startedAt_(0), tickAt_(0), ticked_(false), seq_(0), missing_(false) {
        pthread_mutex_init(&mu_, NULL);
    }

    // From the car's callbacks, any thread.
    void gear(DriveGate::Gear g, uint32_t now) { pthread_mutex_lock(&mu_); gate_.gear(g, now); pthread_mutex_unlock(&mu_); }
    void speed(bool moving) { pthread_mutex_lock(&mu_); gate_.speed(moving); pthread_mutex_unlock(&mu_); }

    // The main loop, as often as it likes.
    void tick(bool linkUp, int warmGearbox, uint32_t now) {
        if (ticked_ && uint32_t(now - tickAt_) < uint32_t(kTickMs)) return;
        ticked_ = true;
        tickAt_ = now;
        pthread_mutex_lock(&mu_);
        const DriveGate::Permit p = gate_.next(linkUp, now);         // always, so a drive is known when the setting comes on
        pthread_mutex_unlock(&mu_);
        reap();
        const bool wanted = flagSet(kCarDataFlag) || access(dataFile(kCarProbeRequest).c_str(), F_OK) == 0;
        if (wanted && pid_ <= 0 && (!started_ || uint32_t(now - startedAt_) >= uint32_t(kRestartMs))) start(now);
        if (pid_ <= 0) return;
        // Off: the reader sees the flag go and ends by itself.
        PermitText t;
        t.seq = ++seq_;
        t.ask = p.ask;
        t.park = p.park;
        t.drive = p.drive;
        t.warm = warmGearbox;
        char text[128];
        replaceFile(kCarPermitFile, text, size_t(printPermit(text, sizeof(text), t)));
    }

    // At the daemon's end: the closed input tells the reader; it is not waited for.
    void stop() {
        if (input_ >= 0) close(input_);
        input_ = -1;
        if (pid_ > 0) {
            kill(pid_, SIGTERM);
            unlink(kCarPermitFile);
        }
    }
    bool running() const { return pid_ > 0; }

private:
    void reap() {
        int status = 0;
        if (pid_ <= 0 || waitpid(pid_, &status, WNOHANG) != pid_) return;
        printf("[CarData] reader ended (exit %d, signal %d)\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1,
               WIFSIGNALED(status) ? WTERMSIG(status) : 0);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0) started_ = false;    // it was told to: may start again at once
        pid_ = -1;
        close(input_);
        input_ = -1;
        log_.finish();
        unlink(kCarPermitFile);
        unlink(kCarStatusFile);
        unlink(kCarDataStateFile);
    }

    void start(uint32_t now) {
        started_ = true;
        startedAt_ = now;
        const FilePath path = appFile(kCarDataProgram);
        if (access(path.c_str(), X_OK) != 0) {
            if (!missing_) printf("[CarData] on, but %s is not installed\n", path.c_str());
            missing_ = true;
            return;
        }
        missing_ = false;
        int in[2], out[2];
        if (pipe(in) != 0) return;
        if (pipe(out) != 0) { close(in[0]); close(in[1]); return; }
        for (int i = 0; i < 2; ++i) { fcntl(in[i], F_SETFD, FD_CLOEXEC); fcntl(out[i], F_SETFD, FD_CLOEXEC); }
        char* argv[] = {const_cast<char*>(path.c_str()), const_cast<char*>("--run"), 0};
        pid_ = aa_cluster::spawn_mapped(path.c_str(), argv, in[0], out[1], out[1]);
        const int err = errno;
        close(in[0]);
        close(out[1]);
        if (pid_ <= 0) {
            printf("[CarData] can't start %s: %s\n", path.c_str(), strerror(err));
            pid_ = -1;
            close(in[1]);
            close(out[0]);
            return;
        }
        input_ = in[1];
        log_.start(out[0]);
        printf("[CarData] reader started, pid %ld\n", (long)pid_);
    }

    pthread_mutex_t mu_;             // the gate
    DriveGate gate_;
    aa_cluster::ServiceLog log_;     // the rest: the main loop only
    pid_t pid_;
    int input_;
    bool started_;
    uint32_t startedAt_, tickAt_;
    bool ticked_;
    unsigned seq_;
    bool missing_;
    CarDataHost(const CarDataHost&);
    CarDataHost& operator=(const CarDataHost&);
};

} // namespace car
} // namespace nbt

#endif
