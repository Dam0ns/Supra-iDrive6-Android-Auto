/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/* rghook.c is written for clang; QNX 6.5's GCC 4.4.2 has only the older atomics. Full barriers, so never weaker. */
#ifndef CP_LINK_COMPAT_H
#define CP_LINK_COMPAT_H
#if defined(__GNUC__) && !defined(__clang__) && (__GNUC__ == 4 && __GNUC_MINOR__ < 7)
#define __ATOMIC_ACQUIRE 0
#define __ATOMIC_RELEASE 0
#define __ATOMIC_ACQ_REL 0
#if defined(__QNXNTO__) && defined(__arm__)
/* QNX GCC 4.4 emits unresolved __sync_* calls for ARM: the same exchange as milestone-7's native/atomic.hpp. */
static __inline__ int cp_swap(volatile int* p, int v) {
    int old, status;
    __asm__ __volatile__("dmb\n1:\tldrex %0, [%2]\n\tstrex %1, %3, [%2]\n\t"
                         "cmp %1, #0\n\tbne 1b\n\tdmb"
                         : "=&r"(old), "=&r"(status)
                         : "r"(p), "r"(v)
                         : "cc", "memory");
    return old;
}
#else
static __inline__ int cp_swap(volatile int* p, int v) {
    int old;
    do old = *p; while (!__sync_bool_compare_and_swap(p, old, v));
    return old;
}
#endif
#define __atomic_exchange_n(p, v, order) cp_swap((p), (v))
#define __atomic_store_n(p, v, order) ((void)cp_swap((p), (v)))
#endif
#endif
