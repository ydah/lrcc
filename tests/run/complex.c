#include <complex.h>
#include <stdarg.h>
static_assert(sizeof(float complex) == 8 && alignof(float complex) == 4);
static_assert(sizeof(double complex) == 16 && alignof(double complex) == 8);
static_assert(sizeof(long double complex) == 32 && alignof(long double complex) == 16);
static double complex z = 2.0 + 3.0 * I;
static long double complex fetch(int first, ...) {
    va_list ap;
    va_start(ap, first);
    float complex x = va_arg(ap, float complex);
    double complex y = va_arg(ap, double complex);
    long double complex w = va_arg(ap, long double complex);
    va_end(ap);
    return x + y + w;
}
int main(void) {
    float complex a = z;
    double complex b = CMPLX(1, 2);
    long double complex c = fetch(0, a, b, CMPLXL(1, 1));
    if (creall(c) != 4 || cimagl(c) != 6 || c != 2 * z) return 1;
    if (z * b != CMPLX(-4, 7) || a * I != CMPLXF(-3, 2)) return 2;
    if ((c * b) / b != c || -c != CMPLXL(-4, -6)) return 3;
    if ((int)z != 2 || !I || (bool)CMPLX(-0.0, 0.0)) return 4;
    c += b;
    c *= I;
    if (c != CMPLXL(-8, 5) || c == -8 || (double)c != -8) return 5;
    double zero = 0.0;
    double complex inf = CMPLX(1 / zero, -0.0);
    if (1 / cimag(inf + 1) >= 0 || cimag(inf * 2) != 0) return 6;
    if (creal(2 * inf) <= 0 || 1 / cimag(inf / 2) >= 0) return 7;
    return creal(z) * 21;
}
