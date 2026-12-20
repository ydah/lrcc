struct Pair { int a, b; };
int total(int *values) { return values[0] + values[1]; }
int main(void) {
    int x = 3;
    struct Pair *p = &(struct Pair){.b = x * 2};
    if (p->a || p->b != 6 || (int){5} != 5) return 1;
    int count = 0;
    for (int i = 0; i < 3; ++i)
        count += ((int[]){1, i})[1];
    return total((int[]){count, 39});
}
