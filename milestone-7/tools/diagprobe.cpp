// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// diagprobe: does this car tell the head unit its filter regeneration, exhaust and gearbox temperatures? Reads only
// (src/car/diag_read.hpp), one request a second, about 15 in all, then closes the connection. By hand, car parked, with no
// diagnostic cable or app connected: it can't see a tester that has its own connection to the gateway.
//   usage: diagprobe                    prints what it would ask; opens no connection
//          diagprobe --go GATEWAY_IP    asks. The address: `vinprobe -q -z` prints who answers
//                               (it broadcasts identification requests, UDP 13400 and 6811).
#include "../src/car/diag_read.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>

static volatile bool g_stop = false;
static void on_signal(int) { g_stop = true; }

static int open_gateway(const char* ip) {
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(6801);
    if (inet_pton(AF_INET, ip, &to.sin_addr) != 1) { fprintf(stderr, "not an IPv4 address: %s\n", ip); return -1; }
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) { perror("socket"); if (fd >= 0) close(fd); return -1; }
    int err = 0;
    if (connect(fd, (sockaddr*)&to, sizeof(to)) < 0) {
        err = errno;
        pollfd p = {fd, POLLOUT, 0};
        if (err == EINPROGRESS) {
            socklen_t n = sizeof(err);
            if (poll(&p, 1, 2000) != 1) err = ETIMEDOUT;
            else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) < 0) err = errno;
        }
    }
    if (err) { fprintf(stderr, "no connection to %s:6801: %s\n", ip, strerror(err)); close(fd); return -1; }
    return fd;
}

int main(int argc, char** argv) {
    if (argc != 3 || strcmp(argv[1], "--go")) {
        printf("diagprobe: reads only. It would ask, one request a second:\n"
               "  engine 12:  01 00/20/40/60/80 (which values exist), then of those that exist\n"
               "              01 05 coolant, 01 46 outside, 01 5C oil, 01 78 exhaust temperature,\n"
               "              01 7A filter pressure, 01 7C filter temperature, 01 8B regeneration\n"
               "  gearbox 18: 22 DA12 oil temperature\n"
               "Nothing was sent. To ask: diagprobe --go GATEWAY_IP (car parked, nothing on the diagnostic\n"
               "socket: another tester can't be seen from here)\n");
        return argc == 1 ? 0 : 2;
    }
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);                                     // the SSH link went away
    const int fd = open_gateway(argv[2]);
    if (fd < 0) return 1;
    diag::Link link(fd);
    const int rc = diag::Probe(link, stdout, diag::gentle(), &g_stop).run();
    close(fd);
    return rc;
}
