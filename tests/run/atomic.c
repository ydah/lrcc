_Atomic unsigned char counter = 255;
int main(void) {
    _Atomic(short) s = -7;
    _Atomic int n = 2;
    long _Atomic l = 1L << 41;
    if (counter++ != 255 || counter != 0 || --counter != 255) return 1;
    if ((s += 3) != -4 || (s *= -5) != 20 || s-- != 20 || s != 19) return 2;
    if ((n <<= 3) != 16 || (n |= 5) != 21 || (n ^= 1) != 20 || (n /= 4) != 5) return 3;
    if (l++ != (1L << 41) || (l = 10) != 10 || l != 10) return 4;
    _Atomic double d = 0.5;
    if (d++ != 0.5 || (d *= 3) != 4.5 || (d -= 1) != 3.5) return 5;
    int a[3] = {};
    int * _Atomic p = a;
    if (p++ != a || (p += 1) != a + 2 || p != a + 2) return 6;
    _Atomic int arr[2] = {42, 6};
    int i = 0, j = 3;
    if ((arr[i++] %= j++) || i != 1 || j != 4 || arr[0] != 0) return 7;
    return 42;
}
