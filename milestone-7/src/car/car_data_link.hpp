// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CAR_DATA_LINK_HPP
#define CAR_CAR_DATA_LINK_HPP

// The way from the reader's process to an ECU: a client of its own on the MOST server, one request at a time through the
// tunnel (car_data.hpp). The order of the steps (register, name the key 06F0, wait until the server announces the
// device, sign off at the end) and the waiting times follow iDriveDeck's most_link.c and dsi_client.c (MIT License,
// Copyright (c) 2026 ID6 Apps contributors); the DSI client underneath is this project's.
// It never opens the network connection to the gateway (HSFZ, port 6801) that a diagnostic cable uses.

#include "car/car_data_schedule.hpp"
#include "dsi_client.hpp"
#include "most/ids.hpp"
#include "most/msg.hpp"
#include "most/reassembler.hpp"
#include "most/registry.hpp"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>

namespace nbt {
namespace car {

class CarDataLink : public Asker {
public:
    // Every message to and from the tunnel as it was, for the probe and the log. Never holds a lock.
    typedef void (*RawCb)(const char* way, int ms, const uint8_t* p, size_t n, void* user);
    enum { kWaitMs = 2000, kPatienceMs = 5000, kRawKept = 8 };

    CarDataLink()
        : raw_(NULL), rawUser_(NULL), opened_(false), client_(0), self_(0), registered_(false), refused_(false),
          target_(0), listed_(0), waiting_(false), ecu_(0), qn_(0), done_(false), pending_(false), outcome_(kSilence), nRaw_(0) {
        pthread_mutex_init(&lock_, NULL);
        pthread_mutex_init(&sendLock_, NULL);
        pthread_condattr_t c;
        pthread_condattr_init(&c);
        pthread_condattr_setclock(&c, CLOCK_MONOTONIC);
        pthread_cond_init(&cond_, &c);
        pthread_condattr_destroy(&c);
    }
    void setRaw(RawCb cb, void* user) { raw_ = cb; rawUser_ = user; }

    // One client for the life of the process; the server coming back is handled by the DSI library's callbacks.
    bool open() {
        if (opened_) return true;
        dsi_.setQuiet(true);
        dsi_.setQuietTx(true);
        dsi_.setCallbacks(&CarDataLink::attachedTramp, &CarDataLink::dataTramp, this);
        dsi_.setDetachCallback(&CarDataLink::detachedTramp);
        opened_ = dsi_.open(most::kServerInterface, most::kServerRole, most::kInterfaceMajor, most::kInterfaceMinor);
        return opened_;
    }
    // Waits until the tunnel's device is there.
    bool ready(int waitMs) {
        timespec until = in(waitMs);
        pthread_mutex_lock(&lock_);
        while (!target_ && !refused_ && pthread_cond_timedwait(&cond_, &lock_, &until) != ETIMEDOUT) {}
        const bool ok = target_ != 0;
        pthread_mutex_unlock(&lock_);
        return ok;
    }
    const char* trouble() const {
        pthread_mutex_lock(&lock_);
        const char* const t = !opened_ ? "no DSI library or server" : refused_ ? "the MOST server refused the registration"
            : !registered_ ? "no answer to the registration" : target_ ? "none"
            : listed_ > 0 ? "06/F0 is in the car's list, but was not announced" : listed_ < 0 ? "06/F0 is not in the car's list"
                          : "the server sent no list of devices";
        pthread_mutex_unlock(&lock_);
        return t;
    }
    // Signs off. No request is waiting (one thread asks), and none leaves anything behind in the car.
    void close() {
        pthread_mutex_lock(&lock_);
        const bool up = registered_;
        const uint32_t client = client_;
        registered_ = false;
        target_ = 0;
        pthread_mutex_unlock(&lock_);
        if (!up) return;
        send(kReqUnregisterDevCtrls, keyRequest(client));
        send(kReqUnregisterClient, std::vector<uint8_t>());
    }

    virtual Outcome ask(int ecu, const uint8_t* q, size_t n, Answer& a) {
        uint8_t frame[kTunnelHead + kInnerMax];
        const size_t size = buildTunnel(ecu, q, n, frame);
        if (!size) return kForbidden;
        if (!open() || !ready(kWaitMs)) return kNoLink;
        const uint32_t start = nowMs();
        pthread_mutex_lock(&lock_);
        most::Msg m;
        m.txType = 0;
        m.varTag = 1;
        m.varVal = 0;
        m.dst = target_;
        m.src = self_;
        m.fblock = kTunnelFBlock;
        m.inst = kTunnelInst;
        m.fkt = kTunnelFkt;
        m.opType = most::kOpSet;                                     // a method's Start
        m.hdrTag = client_ & 0xFFFF;
        m.data.assign(frame, frame + size);
        std::vector<uint8_t> req;
        most::putLe32(req, client_);
        ecu_ = ecu;
        memcpy(q_, q, n);
        qn_ = n;
        waiting_ = true;
        done_ = pending_ = false;
        outcome_ = kSilence;
        answer_ = Answer();
        nRaw_ = 0;
        pthread_mutex_unlock(&lock_);
        const std::vector<uint8_t> body = most::buildMessage(m);
        req.insert(req.end(), body.begin(), body.end());
        if (raw_) raw_("tx", 0, frame, size, rawUser_);
        const bool sent = send(most::kReqProcessMessage, req);

        timespec until = in(kWaitMs);
        const timespec last = in(kPatienceMs);
        pthread_mutex_lock(&lock_);
        while (sent && !done_) {
            if (pending_) {                                          // "wait": from now again, but not for ever
                pending_ = false;
                outcome_ = kStillPending;
                until = in(kWaitMs);
                if (later(until, last)) until = last;
            }
            if (pthread_cond_timedwait(&cond_, &lock_, &until) == ETIMEDOUT && !done_ && !pending_) break;
        }
        waiting_ = false;
        const Outcome o = sent ? outcome_ : kNoLink;
        a = answer_;
        const int kept = nRaw_;
        pthread_mutex_unlock(&lock_);
        for (int i = 0; i < kept && raw_; ++i)                       // nothing writes them while nobody waits
            raw_("rx", int(rawAt_[i] - start), rawMsg_[i].empty() ? NULL : &rawMsg_[i][0], rawMsg_[i].size(), rawUser_);
        return o;
    }

    static uint32_t nowMs() {
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return uint32_t(t.tv_sec) * 1000u + uint32_t(t.tv_nsec / 1000000);
    }

private:
    enum { kReqUnregisterDevCtrls = 0x5, kReqUnregisterClient = 0x10 };

    static timespec in(int ms) {
        timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        t.tv_sec += ms / 1000;
        t.tv_nsec += long(ms % 1000) * 1000000L;
        if (t.tv_nsec >= 1000000000L) { ++t.tv_sec; t.tv_nsec -= 1000000000L; }
        return t;
    }
    static bool later(const timespec& a, const timespec& b) {
        return a.tv_sec != b.tv_sec ? a.tv_sec > b.tv_sec : a.tv_nsec > b.tv_nsec;
    }
    static std::vector<uint8_t> keyRequest(uint32_t client) {
        return most::buildRegisterDevCtrls(client, std::vector<uint16_t>(1, most::registryKey(kTunnelFBlock, kTunnelInst)));
    }
    bool send(uint32_t id, const std::vector<uint8_t>& p) {
        pthread_mutex_lock(&sendLock_);
        const bool ok = dsi_.sendRequest(id, p);
        pthread_mutex_unlock(&sendLock_);
        return ok;
    }

    static void attachedTramp(DsiClient* c, void* self) {
        CarDataLink* const l = static_cast<CarDataLink*>(self);
        l->gone();
        std::vector<uint8_t> p;
        DsiClient::putString(p, "NBTAAD_CARDATA");
        l->send(most::kReqRegisterClient, p);
        pthread_mutex_lock(&l->sendLock_);
        for (unsigned i = 0; i < most::kClientSubscriptionCount; ++i) c->setNotification(most::kClientSubscriptions[i]);
        pthread_mutex_unlock(&l->sendLock_);
    }
    static void detachedTramp(DsiClient*, void* self) { static_cast<CarDataLink*>(self)->gone(); }
    static void dataTramp(DsiClient*, uint32_t, uint32_t id, uint32_t, const uint8_t* p, uint32_t len, void* self) {
        static_cast<CarDataLink*>(self)->onData(id, p, len);
    }
    void gone() {
        pthread_mutex_lock(&lock_);
        registered_ = false;
        target_ = 0;
        if (waiting_) finish(kNoLink);
        pthread_mutex_unlock(&lock_);
    }
    void finish(Outcome o) {                                         // lock_ held
        outcome_ = o;
        done_ = true;
        pthread_cond_broadcast(&cond_);
    }

    void onData(uint32_t id, const uint8_t* p, uint32_t len) {
        const uint16_t key = most::registryKey(kTunnelFBlock, kTunnelInst);
        if (id == most::kInfoClientResponse && len >= 6) {
            const uint32_t client = most::rdLe32(p);
            pthread_mutex_lock(&lock_);
            refused_ = client == most::kClientRefused;
            registered_ = !refused_;
            client_ = client;
            self_ = most::rdLe16(p + 4);
            pthread_cond_broadcast(&cond_);
            pthread_mutex_unlock(&lock_);
            if (client != most::kClientRefused) send(most::kReqRegisterDevCtrls, keyRequest(client));
        } else if (id == most::kInfoConnect) {                       // a list like the registry's: address, key
            std::vector<most::RegistryEntry> list;
            if (!most::decodeRegistry(p, len, list)) return;
            const most::RegistryEntry* const e = most::findRegistryEntry(list, key);
            if (!e) return;
            pthread_mutex_lock(&lock_);
            target_ = e->address;
            pthread_cond_broadcast(&cond_);
            pthread_mutex_unlock(&lock_);
        } else if (id == most::kInfoKeyVector4 && len >= 4) {        // disconnect: u32 count, keys
            const uint32_t n = most::rdLe32(p);
            for (uint32_t i = 0; i < n && 6 + 2 * i <= len; ++i)
                if (most::rdLe16(p + 4 + 2 * i) == key) {
                    pthread_mutex_lock(&lock_);
                    target_ = 0;
                    if (waiting_) finish(kNoLink);
                    pthread_mutex_unlock(&lock_);
                }
        } else if (id == most::kAttrRegistry) {
            std::vector<most::RegistryEntry> list;
            if (!most::decodeRegistry(p, len, list)) return;
            const bool found = most::findRegistryEntry(list, key) != NULL;
            pthread_mutex_lock(&lock_);
            if (listed_ <= 0) listed_ = found ? 1 : -1;
            pthread_mutex_unlock(&lock_);
        } else if (id == most::kInfoMessage) {
            most::View m, whole;
            if (!most::parseView(p, len, m) || m.fblock != kTunnelFBlock || m.inst != kTunnelInst || m.fkt != kTunnelFkt) return;
            const most::MsgClass c = most::classify(m);
            if (c == most::kTxStatus) return;
            if (c == most::kSegFirst || c == most::kSegMiddle || c == most::kSegLast) {
                if (joiner_.feed(m, c, whole) != most::Reassembler::kJoined) return;
                m = whole;
            }
            onReport(m.data, m.len);
        }
    }
    void onReport(const uint8_t* p, size_t n) {
        pthread_mutex_lock(&lock_);
        if (waiting_ && !done_) {
            if (nRaw_ < kRawKept) {
                rawAt_[nRaw_] = nowMs();
                rawMsg_[nRaw_++].assign(p, p + n);
            }
            const uint8_t* inner;
            size_t len;
            int code;
            const Report r = readReport(p, n, ecu_, q_, qn_, inner, len, code);
            answer_.code = r == kForeign || r == kPending ? answer_.code : code;
            if (r == kPending) {
                pending_ = true;
                pthread_cond_broadcast(&cond_);
            } else if (r == kBusy) finish(kOccupied);
            else if (r == kRefused) finish(kNotPassedOn);
            else if (r == kAnswer) {
                answer_.n = len;
                memcpy(answer_.data, inner, len);
                finish(kAnswered);
            }
        }
        pthread_mutex_unlock(&lock_);
    }

    DsiClient dsi_;
    RawCb raw_;
    void* rawUser_;
    bool opened_;                    // the asking thread only
    most::Reassembler joiner_;       // the DSI thread only
    pthread_mutex_t sendLock_;       // every send, from either thread
    mutable pthread_mutex_t lock_;   // everything below
    pthread_cond_t cond_;
    uint32_t client_;
    uint16_t self_;
    bool registered_, refused_;
    uint16_t target_;
    int listed_;
    bool waiting_;
    int ecu_;
    uint8_t q_[kInnerMax];
    size_t qn_;
    bool done_, pending_;
    Outcome outcome_;
    Answer answer_;
    uint32_t rawAt_[kRawKept];
    std::vector<uint8_t> rawMsg_[kRawKept];
    int nRaw_;
    CarDataLink(const CarDataLink&);
    CarDataLink& operator=(const CarDataLink&);
};

} // namespace car
} // namespace nbt

#endif
