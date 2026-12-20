#ifndef __GNUC_VA_LIST
#define __GNUC_VA_LIST
typedef __builtin_va_list __gnuc_va_list;
#endif

#ifdef __need___va_list
#undef __need___va_list
#elif !defined(_LRCC_STDARG_H)
#define _LRCC_STDARG_H
#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_STDARG_H__ 202311L
#endif
typedef __gnuc_va_list va_list;
#if __STDC_VERSION__ <= 201710L
#define va_start(ap, last) __builtin_va_start(ap)
#else
#define va_start(ap, ...) __builtin_va_start(ap)
#endif
#define va_arg(ap, type) __builtin_va_arg(ap, type)
#define va_end(ap) __builtin_va_end(ap)
#define va_copy(dest, src) __builtin_va_copy(dest, src)
#endif
