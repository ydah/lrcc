typedef _BitInt(65) S;
static_assert(((S)1 << 63) * -2 == (S)0x10000000000000000uwb);
static_assert((S)0xffffffffffffffffULL + 0 == 0xffffffffffffffffULL);
static_assert(-2147483647 - 1 == (int)0x80000000u);
static_assert((unsigned _BitInt(65))0 - 1 == 0x1ffffffffffffffffuwb);
static_assert(((S)-2 * 3) / -2 == 3);
static_assert(((S)-2 * 0) == 0);
static S minimum = -0x1p64;
static unsigned _BitInt(65) zero = -0.75;
int main(void) {
    if (minimum != (S)0x10000000000000000uwb || zero) return 1;
    return 42;
}
