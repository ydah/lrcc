#ifndef _LRCC_STDATOMIC_H
#define _LRCC_STDATOMIC_H
#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_STDATOMIC_H__ 202311L
#endif
#include <stdint.h>

#define ATOMIC_BOOL_LOCK_FREE 2
#define ATOMIC_CHAR_LOCK_FREE 2
#define ATOMIC_CHAR8_T_LOCK_FREE 2
#define ATOMIC_CHAR16_T_LOCK_FREE 2
#define ATOMIC_CHAR32_T_LOCK_FREE 2
#define ATOMIC_WCHAR_T_LOCK_FREE 2
#define ATOMIC_SHORT_LOCK_FREE 2
#define ATOMIC_INT_LOCK_FREE 2
#define ATOMIC_LONG_LOCK_FREE 2
#define ATOMIC_LLONG_LOCK_FREE 2
#define ATOMIC_POINTER_LOCK_FREE 2

typedef enum {
    memory_order_relaxed, memory_order_consume, memory_order_acquire,
    memory_order_release, memory_order_acq_rel, memory_order_seq_cst
} memory_order;
#define kill_dependency(y) (y)

typedef _Atomic _Bool atomic_bool;
typedef _Atomic char atomic_char;
typedef _Atomic signed char atomic_schar;
typedef _Atomic unsigned char atomic_uchar;
typedef _Atomic short atomic_short;
typedef _Atomic unsigned short atomic_ushort;
typedef _Atomic int atomic_int;
typedef _Atomic unsigned atomic_uint;
typedef _Atomic long atomic_long;
typedef _Atomic unsigned long atomic_ulong;
typedef _Atomic long long atomic_llong;
typedef _Atomic unsigned long long atomic_ullong;
typedef _Atomic unsigned char atomic_char8_t;
typedef _Atomic unsigned short atomic_char16_t;
typedef _Atomic unsigned int atomic_char32_t;
typedef _Atomic __WCHAR_TYPE__ atomic_wchar_t;
typedef _Atomic __SIZE_TYPE__ atomic_size_t;
typedef _Atomic __PTRDIFF_TYPE__ atomic_ptrdiff_t;
typedef _Atomic intptr_t atomic_intptr_t;
typedef _Atomic uintptr_t atomic_uintptr_t;
typedef _Atomic intmax_t atomic_intmax_t;
typedef _Atomic uintmax_t atomic_uintmax_t;

#define __LRCC_ATOMIC_TYPES(n) \
    typedef _Atomic int_least##n##_t atomic_int_least##n##_t; \
    typedef _Atomic uint_least##n##_t atomic_uint_least##n##_t; \
    typedef _Atomic int_fast##n##_t atomic_int_fast##n##_t; \
    typedef _Atomic uint_fast##n##_t atomic_uint_fast##n##_t
__LRCC_ATOMIC_TYPES(8);
__LRCC_ATOMIC_TYPES(16);
__LRCC_ATOMIC_TYPES(32);
__LRCC_ATOMIC_TYPES(64);
#undef __LRCC_ATOMIC_TYPES

#define ATOMIC_VAR_INIT(v) (v)
#define atomic_init(p,v) ((void)(*(p) = (v)))
#define atomic_is_lock_free(p) __lrcc_atomic_is_lock_free(p)
#define atomic_thread_fence(order) __atomic_thread_fence(order)
#define atomic_signal_fence(order) __atomic_signal_fence(order)
#define atomic_load_explicit(p,m) __atomic_load_n(p,m)
#define atomic_store_explicit(p,v,m) __atomic_store_n(p,v,m)
#define atomic_exchange_explicit(p,v,m) __atomic_exchange_n(p,v,m)
#define atomic_compare_exchange_strong_explicit(p,e,v,s,f) __atomic_compare_exchange_n(p,e,v,0,s,f)
#define atomic_compare_exchange_weak_explicit(p,e,v,s,f) __atomic_compare_exchange_n(p,e,v,1,s,f)
#define atomic_fetch_add_explicit(p,v,m) __lrcc_atomic_fetch_add(p,v,m)
#define atomic_fetch_sub_explicit(p,v,m) __lrcc_atomic_fetch_sub(p,v,m)
#define atomic_fetch_and_explicit(p,v,m) __atomic_fetch_and(p,v,m)
#define atomic_fetch_or_explicit(p,v,m) __atomic_fetch_or(p,v,m)
#define atomic_fetch_xor_explicit(p,v,m) __atomic_fetch_xor(p,v,m)
#define atomic_load(p) atomic_load_explicit(p,memory_order_seq_cst)
#define atomic_store(p,v) atomic_store_explicit(p,v,memory_order_seq_cst)
#define atomic_exchange(p,v) atomic_exchange_explicit(p,v,memory_order_seq_cst)
#define atomic_compare_exchange_strong(p,e,v) \
    atomic_compare_exchange_strong_explicit(p,e,v,memory_order_seq_cst,memory_order_seq_cst)
#define atomic_compare_exchange_weak(p,e,v) \
    atomic_compare_exchange_weak_explicit(p,e,v,memory_order_seq_cst,memory_order_seq_cst)
#define atomic_fetch_add(p,v) atomic_fetch_add_explicit(p,v,memory_order_seq_cst)
#define atomic_fetch_sub(p,v) atomic_fetch_sub_explicit(p,v,memory_order_seq_cst)
#define atomic_fetch_and(p,v) atomic_fetch_and_explicit(p,v,memory_order_seq_cst)
#define atomic_fetch_or(p,v) atomic_fetch_or_explicit(p,v,memory_order_seq_cst)
#define atomic_fetch_xor(p,v) atomic_fetch_xor_explicit(p,v,memory_order_seq_cst)

typedef atomic_bool atomic_flag;
#define ATOMIC_FLAG_INIT 0
#define atomic_flag_test_and_set_explicit(p,m) atomic_exchange_explicit(p,1,m)
#define atomic_flag_test_and_set(p) atomic_exchange(p,1)
#define atomic_flag_clear_explicit(p,m) atomic_store_explicit(p,0,m)
#define atomic_flag_clear(p) atomic_store(p,0)
#endif
