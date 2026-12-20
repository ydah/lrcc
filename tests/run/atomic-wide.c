#include <stdatomic.h>
typedef unsigned _BitInt(129) U;
int main(void) {
    _Atomic(U) x = 1;
    U high = (U)1 << 100;
    x += high;
    if (x++ != high + 1) return 1;
    x <<= 1;
    if (x != (high << 1) + 4) return 2;
    int n = 3;
    int a[n][n];
    int (*_Atomic p)[n] = a;
    ++p;
    if (p != a + 1) return 3;
    if (atomic_fetch_add(&p, 1) != a + 1 || p != a + 2) return 4;
    if (atomic_fetch_sub(&x, high) != (high << 1) + 4 || x != high + 4) return 5;
    _Atomic int k = 1;
    U count = 20;
    k += count;
    if (k != 21) return 6;
    count = 1;
    k <<= count;
    if (k != 42) return 7;
    p -= count;
    if (p != a + 1) return 8;
    a[1][2] = k;
    if ((a + count)[0][2] != 42 || (*(count + a))[2] != 42) return 9;
    return 42;
}
