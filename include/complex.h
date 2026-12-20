#ifndef _LRCC_COMPLEX_H
#define _LRCC_COMPLEX_H
#if __STDC_VERSION__ >= 202311L
#define __STDC_VERSION_COMPLEX_H__ 202311L
#endif
#define complex _Complex
#define _Complex_I __builtin_complex(0.0F, 1.0F)
#define I _Complex_I
#define CMPLXF(x, y) __builtin_complex((float)(x), (float)(y))
#define CMPLX(x, y) __builtin_complex((double)(x), (double)(y))
#define CMPLXL(x, y) __builtin_complex((long double)(x), (long double)(y))

#define __LRCC_COMPLEX_API(T, S) \
    T complex cacos##S(T complex); T complex casin##S(T complex); \
    T complex catan##S(T complex); T complex ccos##S(T complex); \
    T complex csin##S(T complex); T complex ctan##S(T complex); \
    T complex cacosh##S(T complex); T complex casinh##S(T complex); \
    T complex catanh##S(T complex); T complex ccosh##S(T complex); \
    T complex csinh##S(T complex); T complex ctanh##S(T complex); \
    T complex cexp##S(T complex); T complex clog##S(T complex); \
    T cabs##S(T complex); T complex cpow##S(T complex, T complex); \
    T complex csqrt##S(T complex); T carg##S(T complex); \
    T cimag##S(T complex); T complex conj##S(T complex); \
    T complex cproj##S(T complex); T creal##S(T complex)
__LRCC_COMPLEX_API(float, f);
__LRCC_COMPLEX_API(double, );
__LRCC_COMPLEX_API(long double, l);
#undef __LRCC_COMPLEX_API

#define crealf(z) __builtin_crealf(z)
#define creal(z) __builtin_creal(z)
#define creall(z) __builtin_creall(z)
#define cimagf(z) __builtin_cimagf(z)
#define cimag(z) __builtin_cimag(z)
#define cimagl(z) __builtin_cimagl(z)
#endif
