#include <stdckdint.h>
#include <limits.h>

static int calls;
static unsigned long long operand(void) {
    ++calls;
    return ULLONG_MAX;
}

int main(void) {
    static_assert(__STDC_VERSION_STDCKDINT_H__ == 202311L);
    signed char c;
    if (!ckd_add(&c, SCHAR_MAX, 1u) || c != SCHAR_MIN) return 1;
    unsigned char u;
    if (!ckd_sub(&u, 1, 2u) || u != UCHAR_MAX) return 2;
    short s;
    if (ckd_mul(&s, -1, 32768u) || s != SHRT_MIN) return 3;
    unsigned short us;
    if (!ckd_mul(&us, USHRT_MAX, USHRT_MAX) || us != 1) return 4;
    int i = INT_MAX;
    if (!ckd_add(&i, i, 1) || i != INT_MIN) return 5;
    unsigned j;
    if (ckd_sub(&j, -1L, -2) || j != 1) return 6;
    long l;
    if (!ckd_mul(&l, LONG_MIN, -1L) || l != LONG_MIN) return 7;
    unsigned long ul;
    if (ckd_mul(&ul, -17, 0u) || ul != 0) return 8;
    long long ll;
    if (ckd_add(&ll, ULLONG_MAX, LLONG_MIN) || ll != LLONG_MAX) return 9;
    if (!ckd_sub(&ll, LLONG_MIN, ULLONG_MAX) || ll != LLONG_MIN + 1) return 10;
    unsigned long long wide;
    if (!ckd_add(&wide, ULLONG_MAX, 1) || wide != 0) return 11;
    if (!ckd_mul(&wide, ULLONG_MAX, ULLONG_MAX) || wide != 1) return 12;
    if (ckd_sub(&wide, 0UL, LLONG_MIN) || wide != 1ULL << 63) return 13;
    volatile int a[2] = {0, 0};
    int index = 0, minus = -1;
    if (!ckd_add(&a[index++], operand(), minus++)) return 14;
    if (calls != 1 || index != 1 || minus || a[0] != -2 || a[1]) return 15;
    return 42;
}
