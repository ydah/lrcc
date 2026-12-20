int main(void) {
    int a[4];
    int *p = a;
    *p = 10;
    a[1] = *p + 2;
    p[2] = *(p + 1) + 8;
    p++;
    if (&a[3] - p != 2 || sizeof(a) != 16 || sizeof(p) != 8) return 1;
    return a[0] + a[1] + a[2];
}
