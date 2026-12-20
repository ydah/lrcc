#ifndef _LRCC_STDCKDINT_H
#define _LRCC_STDCKDINT_H

#include <limits.h>
#define __STDC_VERSION_STDCKDINT_H__ 202311L

typedef unsigned long long __lrcc_uint;

static inline bool __lrcc_checked(__lrcc_uint *__result, __lrcc_uint __a, bool __sa,
                                  __lrcc_uint __b, bool __sb, int __op,
                                  __lrcc_uint __max, bool __signed_result) {
    // Preserve the mathematical signs independently of the usual arithmetic conversions.
    bool __na = __sa && __a > ULLONG_MAX / 2;
    bool __nb = __sb && __b > ULLONG_MAX / 2;
    if (__na) __a = -__a;
    if (__nb) __b = -__b;
    if (__op == '-') __nb = !__nb;

    __lrcc_uint __magnitude;
    bool __negative, __carry = false;
    if (__op == '*') {
        __negative = __na != __nb;
        __magnitude = __a * __b;
        __carry = __a && __b > ULLONG_MAX / __a;
    } else if (__na == __nb) {
        __negative = __na;
        __magnitude = __a + __b;
        __carry = __magnitude < __a;
    } else {
        __negative = __a < __b ? __nb : __na;
        __magnitude = __a < __b ? __b - __a : __a - __b;
    }
    *__result = __negative ? -__magnitude : __magnitude;
    if (__negative) __max = __signed_result ? __max + 1 : 0;
    return __carry || __magnitude > __max;
}

#define __LRCC_CKD_WRITER(__name, __type, __max, __signed_result)                  \
    static inline bool __name(volatile __type *__out, __lrcc_uint __a, bool __sa,  \
                              __lrcc_uint __b, bool __sb, int __op) {              \
        __lrcc_uint __bits;                                                        \
        bool __overflow = __lrcc_checked(&__bits, __a, __sa, __b, __sb, __op,      \
                                         __max, __signed_result);                   \
        *__out = (__type)__bits;                                                   \
        return __overflow;                                                         \
    }

__LRCC_CKD_WRITER(__lrcc_ckd_sc, signed char, SCHAR_MAX, true)
__LRCC_CKD_WRITER(__lrcc_ckd_uc, unsigned char, UCHAR_MAX, false)
__LRCC_CKD_WRITER(__lrcc_ckd_s, short, SHRT_MAX, true)
__LRCC_CKD_WRITER(__lrcc_ckd_us, unsigned short, USHRT_MAX, false)
__LRCC_CKD_WRITER(__lrcc_ckd_i, int, INT_MAX, true)
__LRCC_CKD_WRITER(__lrcc_ckd_ui, unsigned int, UINT_MAX, false)
__LRCC_CKD_WRITER(__lrcc_ckd_l, long, LONG_MAX, true)
__LRCC_CKD_WRITER(__lrcc_ckd_ul, unsigned long, ULONG_MAX, false)
__LRCC_CKD_WRITER(__lrcc_ckd_ll, long long, LLONG_MAX, true)
__LRCC_CKD_WRITER(__lrcc_ckd_ull, unsigned long long, ULLONG_MAX, false)
#undef __LRCC_CKD_WRITER

#define __LRCC_CKD_SIGNED(__v) ((typeof_unqual(__v))-1 < 0)
#define __LRCC_CKD(__r, __a, __b, __op)                                             \
    _Generic(*(__r), signed char: __lrcc_ckd_sc, unsigned char: __lrcc_ckd_uc,      \
             short: __lrcc_ckd_s, unsigned short: __lrcc_ckd_us,                     \
             int: __lrcc_ckd_i, unsigned int: __lrcc_ckd_ui,                         \
             long: __lrcc_ckd_l, unsigned long: __lrcc_ckd_ul,                       \
             default: _Generic(*(__r), long long: __lrcc_ckd_ll,                     \
                               unsigned long long: __lrcc_ckd_ull, default: (void)0))\
        ((__r), (__a), __LRCC_CKD_SIGNED(__a), (__b), __LRCC_CKD_SIGNED(__b), __op)

#define ckd_add(__r, __a, __b) __LRCC_CKD(__r, __a, __b, '+')
#define ckd_sub(__r, __a, __b) __LRCC_CKD(__r, __a, __b, '-')
#define ckd_mul(__r, __a, __b) __LRCC_CKD(__r, __a, __b, '*')

#endif
