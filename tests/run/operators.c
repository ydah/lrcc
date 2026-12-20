int main(void) {
    int i = 4, *p = &i;
    int values[] = { 2, 4, 8 };
    int *q = values;
    q += 2;
    *p %= 3;
    if (~0 != -1 || *p != 1 || q - values != 2) return 1;
    if (q <= values || *q == 0 || !i) return 2;
    return (i ? *q : values[0]) + 34;
}
