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
    return 42;
}
