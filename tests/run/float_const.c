#include <float.h>
#include <complex.h>
constexpr long double high = 1.0L + LDBL_EPSILON;
constexpr double complex z = CMPLX(2, 3);
static_assert(high > 1);
static_assert((int)3.5L == 3);
static_assert(z == 2 + 3*I);
static_assert(creal(z) == 2);
static_assert((bool)I);
static int truncated = 42.5L;
static bool truth = I;
int main(void) { return truth ? truncated : 1; }
static_assert(16777217 - 16777216.0f == 0);
static_assert(16777217 + CMPLXF(-16777216.0f, 1) == I);
static_assert(9007199254740993LL - 9007199254740992.0 == 0);
