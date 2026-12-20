int main(void) {
    int value = 42;
    int *p = &value;
    unsigned long addr = (unsigned long)p;
    p = 0;
    if (p) return 1;
    p = (int *)addr;
    return p ? *p : 0;
}
