int main(void) {
    int value = 42;
    int *p = &value;
    unsigned long addr = (unsigned long)p;
    p = 0;
    if (p) return 1;
    if (p != (unsigned _BitInt(65))0 || (_BitInt(129))0 != p) return 2;
    p = (int *)addr;
    return p ? *p : 0;
}
