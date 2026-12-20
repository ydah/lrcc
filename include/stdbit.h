#ifndef _LRCC_STDBIT_H
#define _LRCC_STDBIT_H

#define __STDC_VERSION_STDBIT_H__ 202311L
#define __STDC_ENDIAN_LITTLE__ __ORDER_LITTLE_ENDIAN__
#define __STDC_ENDIAN_BIG__ __ORDER_BIG_ENDIAN__
#define __STDC_ENDIAN_NATIVE__ __BYTE_ORDER__

#define __LRCC_STDBIT(T, S, W) \
static inline unsigned int stdc_bit_width_##S(T __x) { \
    unsigned int __n = 0; \
    while (__x) { __x >>= 1; ++__n; } \
    return __n; \
} \
static inline unsigned int stdc_leading_zeros_##S(T __x) { \
    return W - stdc_bit_width_##S(__x); \
} \
static inline unsigned int stdc_trailing_zeros_##S(T __x) { \
    if (!__x) return W; \
    unsigned int __n = 0; \
    while (!(__x & 1)) { __x >>= 1; ++__n; } \
    return __n; \
} \
static inline unsigned int stdc_leading_ones_##S(T __x) { \
    return stdc_leading_zeros_##S((T)~__x); \
} \
static inline unsigned int stdc_trailing_ones_##S(T __x) { \
    return stdc_trailing_zeros_##S((T)~__x); \
} \
static inline unsigned int stdc_first_leading_one_##S(T __x) { \
    return __x ? stdc_leading_zeros_##S(__x) + 1 : 0; \
} \
static inline unsigned int stdc_first_trailing_one_##S(T __x) { \
    return __x ? stdc_trailing_zeros_##S(__x) + 1 : 0; \
} \
static inline unsigned int stdc_first_leading_zero_##S(T __x) { \
    return stdc_first_leading_one_##S((T)~__x); \
} \
static inline unsigned int stdc_first_trailing_zero_##S(T __x) { \
    return stdc_first_trailing_one_##S((T)~__x); \
} \
static inline unsigned int stdc_count_ones_##S(T __x) { \
    unsigned int __n = 0; \
    while (__x) { __x &= __x - 1; ++__n; } \
    return __n; \
} \
static inline unsigned int stdc_count_zeros_##S(T __x) { \
    return W - stdc_count_ones_##S(__x); \
} \
static inline bool stdc_has_single_bit_##S(T __x) { \
    return __x && !(__x & (__x - 1)); \
} \
static inline T stdc_bit_floor_##S(T __x) { \
    return __x ? 1ULL << (stdc_bit_width_##S(__x) - 1) : 0; \
} \
static inline T stdc_bit_ceil_##S(T __x) { \
    if (__x <= 1) return 1; \
    unsigned int __n = stdc_bit_width_##S(__x - 1); \
    return __n < W ? 1ULL << __n : 0; \
}

__LRCC_STDBIT(unsigned char, uc, 8)
__LRCC_STDBIT(unsigned short, us, 16)
__LRCC_STDBIT(unsigned int, ui, 32)
__LRCC_STDBIT(unsigned long, ul, 64)
__LRCC_STDBIT(unsigned long long, ull, 64)
#undef __LRCC_STDBIT

/* lrcc currently treats unsigned long and unsigned long long as compatible. */
#define __LRCC_BIT_CALL(fn, x) \
    _Generic((x), unsigned long long: fn##_ull, \
        default: _Generic((x), unsigned char: fn##_uc, unsigned short: fn##_us, \
                          unsigned int: fn##_ui, unsigned long: fn##_ul, default: (void)0))(x)

#define stdc_leading_zeros(x) __LRCC_BIT_CALL(stdc_leading_zeros, x)
#define stdc_leading_ones(x) __LRCC_BIT_CALL(stdc_leading_ones, x)
#define stdc_trailing_zeros(x) __LRCC_BIT_CALL(stdc_trailing_zeros, x)
#define stdc_trailing_ones(x) __LRCC_BIT_CALL(stdc_trailing_ones, x)
#define stdc_first_leading_zero(x) __LRCC_BIT_CALL(stdc_first_leading_zero, x)
#define stdc_first_leading_one(x) __LRCC_BIT_CALL(stdc_first_leading_one, x)
#define stdc_first_trailing_zero(x) __LRCC_BIT_CALL(stdc_first_trailing_zero, x)
#define stdc_first_trailing_one(x) __LRCC_BIT_CALL(stdc_first_trailing_one, x)
#define stdc_count_zeros(x) __LRCC_BIT_CALL(stdc_count_zeros, x)
#define stdc_count_ones(x) __LRCC_BIT_CALL(stdc_count_ones, x)
#define stdc_has_single_bit(x) __LRCC_BIT_CALL(stdc_has_single_bit, x)
#define stdc_bit_width(x) __LRCC_BIT_CALL(stdc_bit_width, x)
#define stdc_bit_floor(x) __LRCC_BIT_CALL(stdc_bit_floor, x)
#define stdc_bit_ceil(x) __LRCC_BIT_CALL(stdc_bit_ceil, x)

#endif
