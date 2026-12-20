#include <limits.h>
typedef unsigned _BitInt(5) U5;
typedef _BitInt(9) S9;
static U5 add(U5 a, U5 b) { return a + b; }
static S9 minus = (S9)511;
static_assert(BITINT_MAXWIDTH >= 64);
static_assert(sizeof(31uwb) == 1);
static_assert(sizeof(255WB) == 2);
static_assert((U5)31 + (U5)1 == 0);
int main(void) {
    U5 n = 30;
    S9 m = -250;
    if (add(n, 4) != 2 || minus != -1 || m >> 2 != -63) return 1;
    n += 3;
    if (n != 1 || (~n) != 30 || n + 32 != 33) return 2;
    unsigned _BitInt(33) large = 0x1ffffffffuwb;
    if (++large != 0 || (0uWB - 1uWB) != 1) return 3;
    if (_Generic(42wb, _BitInt(7): 0, default: 1)) return 4;
    return (unsigned _BitInt(64))42;
}
