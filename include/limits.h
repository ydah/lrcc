#ifndef _LRCC_LIMITS_H
#define _LRCC_LIMITS_H
#if __STDC_HOSTED__ && __has_include_next(<limits.h>)
#ifdef __GNUC__
/* glibc otherwise searches for another compiler-provided limits.h. */
#define _GCC_LIMITS_H_ 1
#define LLONG_MIN (-9223372036854775807LL - 1LL)
#define LLONG_MAX 9223372036854775807LL
#define ULLONG_MAX 18446744073709551615ULL
#endif
#include_next <limits.h>
#endif
#if __STDC_VERSION__ >= 202311L && !defined(__STDC_VERSION_LIMITS_H__)
#define __STDC_VERSION_LIMITS_H__ 202311L
#endif
#ifndef CHAR_BIT
#define CHAR_BIT 8
#define SCHAR_MIN (-127 - 1)
#define SCHAR_MAX 127
#define UCHAR_MAX 255
#define CHAR_MIN SCHAR_MIN
#define CHAR_MAX SCHAR_MAX
#define SHRT_MIN (-32767 - 1)
#define SHRT_MAX 32767
#define USHRT_MAX 65535
#define INT_MIN (-2147483647 - 1)
#define INT_MAX 2147483647
#define UINT_MAX 4294967295U
#define LONG_MIN (-9223372036854775807L - 1L)
#define LONG_MAX 9223372036854775807L
#define ULONG_MAX 18446744073709551615UL
#define LLONG_MIN (-9223372036854775807LL - 1LL)
#define LLONG_MAX 9223372036854775807LL
#define ULLONG_MAX 18446744073709551615ULL
#ifndef MB_LEN_MAX
#define MB_LEN_MAX 16
#endif
#endif
#ifndef BOOL_WIDTH
#define BOOL_WIDTH 1
#define BOOL_MAX 1
#endif
#ifndef CHAR_WIDTH
#define CHAR_WIDTH 8
#define SCHAR_WIDTH 8
#define UCHAR_WIDTH 8
#define SHRT_WIDTH 16
#define USHRT_WIDTH 16
#define INT_WIDTH 32
#define UINT_WIDTH 32
#define LONG_WIDTH 64
#define ULONG_WIDTH 64
#define LLONG_WIDTH 64
#define ULLONG_WIDTH 64
#endif
#undef BITINT_MAXWIDTH
#define BITINT_MAXWIDTH 4096
#endif
