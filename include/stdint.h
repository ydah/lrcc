#ifndef _LRCC_STDINT_H
#define _LRCC_STDINT_H
#if __STDC_HOSTED__ && __has_include_next(<stdint.h>)
#include_next <stdint.h>
#else
#include <limits.h>

typedef signed char int8_t;
typedef unsigned char uint8_t;
#define INT8_WIDTH 8
#define UINT8_WIDTH 8
#define INT8_MIN SCHAR_MIN
#define INT8_MAX SCHAR_MAX
#define UINT8_MAX UCHAR_MAX
#define INT8_C(x) x
#define UINT8_C(x) x

typedef signed short int16_t;
typedef unsigned short uint16_t;
#define INT16_WIDTH 16
#define UINT16_WIDTH 16
#define INT16_MIN SHRT_MIN
#define INT16_MAX SHRT_MAX
#define UINT16_MAX USHRT_MAX
#define INT16_C(x) x
#define UINT16_C(x) x

typedef signed int int32_t;
typedef unsigned int uint32_t;
#define INT32_WIDTH 32
#define UINT32_WIDTH 32
#define INT32_MIN INT_MIN
#define INT32_MAX INT_MAX
#define UINT32_MAX UINT_MAX
#define INT32_C(x) x
#define UINT32_C(x) x ## U

typedef signed long int64_t;
typedef unsigned long uint64_t;
#define INT64_WIDTH 64
#define UINT64_WIDTH 64
#define INT64_MIN LONG_MIN
#define INT64_MAX LONG_MAX
#define UINT64_MAX ULONG_MAX
#define INT64_C(x) x ## L
#define UINT64_C(x) x ## UL

typedef int64_t intptr_t;
#define INTPTR_WIDTH INT64_WIDTH
#define INTPTR_MIN INT64_MIN
#define INTPTR_MAX INT64_MAX
typedef uint64_t uintptr_t;
#define UINTPTR_WIDTH UINT64_WIDTH
#define UINTPTR_MAX UINT64_MAX

typedef int64_t intmax_t;
#define INTMAX_WIDTH INT64_WIDTH
#define INTMAX_MIN INT64_MIN
#define INTMAX_MAX INT64_MAX
typedef uint64_t uintmax_t;
#define UINTMAX_WIDTH UINT64_WIDTH
#define UINTMAX_MAX UINT64_MAX

typedef int8_t int_least8_t;
#define INT_LEAST8_WIDTH INT8_WIDTH
#define INT_LEAST8_MIN INT8_MIN
#define INT_LEAST8_MAX INT8_MAX
typedef uint8_t uint_least8_t;
#define UINT_LEAST8_WIDTH UINT8_WIDTH
#define UINT_LEAST8_MAX UINT8_MAX

typedef int8_t int_fast8_t;
#define INT_FAST8_WIDTH INT8_WIDTH
#define INT_FAST8_MIN INT8_MIN
#define INT_FAST8_MAX INT8_MAX
typedef uint8_t uint_fast8_t;
#define UINT_FAST8_WIDTH UINT8_WIDTH
#define UINT_FAST8_MAX UINT8_MAX

typedef int16_t int_least16_t;
#define INT_LEAST16_WIDTH INT16_WIDTH
#define INT_LEAST16_MIN INT16_MIN
#define INT_LEAST16_MAX INT16_MAX
typedef uint16_t uint_least16_t;
#define UINT_LEAST16_WIDTH UINT16_WIDTH
#define UINT_LEAST16_MAX UINT16_MAX

typedef int64_t int_fast16_t;
#define INT_FAST16_WIDTH INT64_WIDTH
#define INT_FAST16_MIN INT64_MIN
#define INT_FAST16_MAX INT64_MAX
typedef uint64_t uint_fast16_t;
#define UINT_FAST16_WIDTH UINT64_WIDTH
#define UINT_FAST16_MAX UINT64_MAX

typedef int32_t int_least32_t;
#define INT_LEAST32_WIDTH INT32_WIDTH
#define INT_LEAST32_MIN INT32_MIN
#define INT_LEAST32_MAX INT32_MAX
typedef uint32_t uint_least32_t;
#define UINT_LEAST32_WIDTH UINT32_WIDTH
#define UINT_LEAST32_MAX UINT32_MAX

typedef int64_t int_fast32_t;
#define INT_FAST32_WIDTH INT64_WIDTH
#define INT_FAST32_MIN INT64_MIN
#define INT_FAST32_MAX INT64_MAX
typedef uint64_t uint_fast32_t;
#define UINT_FAST32_WIDTH UINT64_WIDTH
#define UINT_FAST32_MAX UINT64_MAX

typedef int64_t int_least64_t;
#define INT_LEAST64_WIDTH INT64_WIDTH
#define INT_LEAST64_MIN INT64_MIN
#define INT_LEAST64_MAX INT64_MAX
typedef uint64_t uint_least64_t;
#define UINT_LEAST64_WIDTH UINT64_WIDTH
#define UINT_LEAST64_MAX UINT64_MAX

typedef int64_t int_fast64_t;
#define INT_FAST64_WIDTH INT64_WIDTH
#define INT_FAST64_MIN INT64_MIN
#define INT_FAST64_MAX INT64_MAX
typedef uint64_t uint_fast64_t;
#define UINT_FAST64_WIDTH UINT64_WIDTH
#define UINT_FAST64_MAX UINT64_MAX

#define INTMAX_C(x) INT64_C(x)
#define UINTMAX_C(x) UINT64_C(x)
#define PTRDIFF_WIDTH 64
#define PTRDIFF_MIN LONG_MIN
#define PTRDIFF_MAX LONG_MAX
#define SIZE_WIDTH 64
#define SIZE_MAX ULONG_MAX
#define WCHAR_WIDTH 32
#define WCHAR_MIN INT_MIN
#define WCHAR_MAX INT_MAX
#define WINT_WIDTH 32
#define WINT_MIN 0U
#define WINT_MAX UINT_MAX
#define SIG_ATOMIC_WIDTH 32
#define SIG_ATOMIC_MIN INT_MIN
#define SIG_ATOMIC_MAX INT_MAX
#endif
#if __STDC_VERSION__ >= 202311L && !defined(__STDC_VERSION_STDINT_H__)
#define __STDC_VERSION_STDINT_H__ 202311L
#endif
#endif
