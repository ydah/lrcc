static int accumulate(int n) {
    int s = 0;
    for (int i = 0; i < n; ++i) {
        if (i == 3) continue;
        s += i;
    }
    while (n > 0) {
        --n;
        if (n == 5) break;
    }
    do s--; while (n-- > 5);
    return s + 1;
}
int main(void) {
    int x = 1;
    if (0 && ++x) return 1;
    if (1 || ++x) x += 1;
    {
        int x = (3 << 2) | 5;
        if ((x ^ 15) != 2 || (x & 1) == 0) return 2;
    }
    return x == 2 ? accumulate(10) : 3;
}
