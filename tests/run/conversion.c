double negative_unsigned = -1U;
long conditional = 1 ? -1 : 0u;
int main(void) {
    unsigned int a = 0xffff'ffff;
    long one = 0b1;
    int neg = -4;
    neg >>= 1u;
    if (neg != -2 || conditional != 4294967295L) return 4;
    if (negative_unsigned != 4294967295.0) return 5;
    unsigned char c = 200;
    bool b = 45;
    if (c != 200 || (signed char)255 != -1 || b != 1) return 1;
    if (a + 1 != 0 || a + one != 4294967296L) return 2;
    if (a / 2 != 2147483647 || (a >> 31) != 1) return 3;
    return sizeof(long) + sizeof(int) + 30;
}
