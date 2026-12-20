#include <limits.h>
#include <stdarg.h>

typedef unsigned _BitInt(65) U65;
typedef _BitInt(128) I128;
typedef unsigned _BitInt(129) U129;
typedef _BitInt(257) I257;
static_assert(BITINT_MAXWIDTH >= 257);
static_assert(sizeof(U65) == 16 && alignof(U65) == 8);
static_assert(sizeof(U129) == 24 && alignof(I257) == 8);
static_assert(((U129)1 << 128) > ((U129)1 << 127));
static_assert((U65)18446744073709551615ULL + 1 == 18446744073709551616uwb);
static_assert((I128)-1 < 0);
static I257 bias = -((I257)1 << 200);
static U129 top = 0x100000000000000000000000000000000uwb;

static double large = (I257)1 << 200;
static I257 large_integer = -0x1p200;
static unsigned low = 18446744073709551619uwb;
static_assert(((U129)1 << (U65)128) != 0);
static_assert(((I257)-7 % 3) == -1);

static U65 add(U65 a, U65 b) { return a + b; }
static I257 mul(I257 a, I257 b) { return a * b; }
static I128 var(int n, ...) {
    va_list ap;
    va_start(ap, n);
    U65 a = va_arg(ap, U65);
    U129 b = va_arg(ap, U129);
    va_end(ap);
    return a + (b >> 128);
}

int main(void) {
    U65 x = (U65)1 << 64;
    if (!x || add(x, x) || (x | 3) != 18446744073709551619wb) return 1;
    if (x++ != 18446744073709551616uwb || x-- != 18446744073709551617uwb) return 2;
    if (~x != 18446744073709551615ULL || -x != x) return 3;
    U129 y = x;
    y *= x;
    if (y != top || (y >> 64) != x || var(2, x, y) != x + 1) return 4;
    if (mul(-((I257)1 << 100), (I257)1 << 100) != bias) return 5;
    if ((bias >> 200) != -1 || (bias >> 199) != -2) return 6;
    I257 q = bias / 7, r = bias % 7;
    if (q * 7 + r != bias || r != -4 || bias / -7 != -q) return 7;
    if ((I128)(U129)-1 != -1 || (unsigned long)y || (y ? x : 3) != x) return 8;
    if ((double)y != 0x1p128 || (I257)-0x1p200 != bias) return 9;
    if (large != 0x1p200 || large_integer != bias || low != 3) return 10;
    unsigned _BitInt(BITINT_MAXWIDTH) high = 1;
    high <<= BITINT_MAXWIDTH-1;
    if (high >> (BITINT_MAXWIDTH-1) != 1 || high + high) return 11;
    switch (y) {
    case 0: return 12;
    case (U129)1 << 128: return 42;
    default: return 13;
    }
}
