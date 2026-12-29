// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Which thread of nbt-aad does what, for the load meter (load_meter.hpp): a thread that lives long says its name once
// when it starts. Nothing is measured here. A thread that ended leaves its name; the next one with its number takes it over.
#pragma once
#include <pthread.h>
#include <string.h>

namespace nbt {
namespace load {

struct ThreadNames {
    enum { Max = 40 };
    struct Entry { int tid; const char* name; } entry[Max];
    int count;
};
inline pthread_mutex_t& threadNamesLock() {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    return mu;
}
inline ThreadNames& threadNames() {
    static ThreadNames names;   // zero before any constructor
    return names;
}
inline void nameThread(int tid, const char* name) {
    ThreadNames& t = threadNames();
    pthread_mutex_lock(&threadNamesLock());
    int i = 0;
    while (i < t.count && t.entry[i].tid != tid) ++i;
    if (i < ThreadNames::Max) {
        t.entry[i].tid = tid;
        t.entry[i].name = name;
        if (i == t.count) ++t.count;
    }
    pthread_mutex_unlock(&threadNamesLock());
}
// The calling thread. name: a literal.
inline void nameThread(const char* name) {
#ifdef __QNXNTO__
    nameThread(int(pthread_self()), name);
#else
    (void)name;
#endif
}
inline ThreadNames copyThreadNames() {
    pthread_mutex_lock(&threadNamesLock());
    const ThreadNames t = threadNames();
    pthread_mutex_unlock(&threadNamesLock());
    return t;
}

} // namespace load
} // namespace nbt
