#include <stdatomic.h>
#ifdef __STDC_NO_ATOMICS__
#error atomics unavailable
#endif
static_assert(__STDC_VERSION_STDATOMIC_H__ == 202311L);
static_assert(ATOMIC_INT_LOCK_FREE == 2);
atomic_flag flag = ATOMIC_FLAG_INIT;
struct Triple { long x, y, z; };

int main(void) {
    atomic_uint n;
    atomic_init(&n, 4);
    if (!atomic_is_lock_free(&n) || atomic_fetch_add(&n, 5) != 4) return 1;
    if (atomic_fetch_sub_explicit(&n, 2, memory_order_relaxed) != 9) return 2;
    if (atomic_fetch_and(&n, 6) != 7 || atomic_fetch_or(&n, 9) != 6 ||
        atomic_fetch_xor(&n, 1) != 15 || atomic_load(&n) != 14) return 3;
    unsigned expected = 3;
    if (atomic_compare_exchange_strong(&n, &expected, 5) || expected != 14) return 4;
    while (!atomic_compare_exchange_weak_explicit(&n, &expected, 12,
                                                  memory_order_acq_rel, memory_order_acquire)) {}
    if (atomic_exchange_explicit(&n, 8, memory_order_release) != 12) return 5;
    int order = memory_order_release;
    atomic_store_explicit(&n, 42, order++);
    if (atomic_load_explicit(&n, memory_order_acquire) != 42 || order != memory_order_release + 1)
        return 6;
    if (atomic_flag_test_and_set(&flag) || !atomic_flag_test_and_set(&flag)) return 7;
    atomic_flag_clear_explicit(&flag, memory_order_release);
    if (atomic_flag_test_and_set_explicit(&flag, memory_order_acquire)) return 8;
    atomic_thread_fence(memory_order_seq_cst);
    atomic_signal_fence(memory_order_seq_cst);

    int a[4] = {};
    _Atomic(int *) p = a;
    if (atomic_fetch_add(&p, 2) != a || atomic_fetch_sub(&p, 1) != a + 2 || p != a + 1) return 9;
    int *raw = a;
    if (__atomic_fetch_add(&raw, sizeof(int), 0) != a || raw != a + 1) return 14;
    _Atomic(struct Triple) t;
    struct Triple v = {3, 4, 5}, w = {9, 8, 7};
    atomic_store(&t, v);
    if (atomic_is_lock_free(&t) || atomic_compare_exchange_strong(&t, &w, v)) return 10;
    if (w.x != 3 || w.y != 4 || w.z != 5) return 11;
    v.x = 10;
    if (!atomic_compare_exchange_strong(&t, &w, v)) return 12;
    if (atomic_exchange(&t, w).x != 10 || atomic_load(&t).x != 3) return 13;
    return 42;
}
