#if !defined(__need_size_t) && !defined(__need_ptrdiff_t) && !defined(__need_wchar_t) && !defined(__need_NULL)
#ifndef _LRCC_STDDEF_H
#define _LRCC_STDDEF_H
#define __STDC_VERSION_STDDEF_H__ 202311L
#define __need_size_t
#define __need_ptrdiff_t
#define __need_wchar_t
#define __need_NULL
typedef typeof(nullptr) nullptr_t;
typedef struct { long long __i; long double __f; } max_align_t;
#define offsetof(type, member) __builtin_offsetof(type, member)
#define unreachable() __builtin_unreachable()
#endif
#endif

#ifdef __need_size_t
typedef __SIZE_TYPE__ size_t;
#undef __need_size_t
#endif
#ifdef __need_ptrdiff_t
typedef __PTRDIFF_TYPE__ ptrdiff_t;
#undef __need_ptrdiff_t
#endif
#ifdef __need_wchar_t
typedef __WCHAR_TYPE__ wchar_t;
#undef __need_wchar_t
#endif
#ifdef __need_NULL
#undef NULL
#define NULL ((void *)0)
#undef __need_NULL
#endif
