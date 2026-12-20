#include <float.h>
#include <complex.h>
constexpr long double high = 1.0L + LDBL_EPSILON;
constexpr double complex z = CMPLX(2, 3);
static_assert(high > 1);
static_assert((int)3.5L == 3);
static_assert(z == 2 + 3*I);
static_assert(creal(z) == 2);
static_assert((bool)I);
int main(void) { return 42; }
