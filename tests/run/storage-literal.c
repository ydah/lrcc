struct Pair { int x, y; };
static int *global = &(int){4};
static int *counter(void) {
    return &(static thread_local int){35};
}
static int step(void) {
    struct Pair *p = &(static struct Pair){1, 2};
    return ++p->x;
}
int main(void) {
    static_assert((constexpr int){42} == 42);
    static_assert((constexpr long double){1.5L} > 1.0L);
    if (step() != 2 || step() != 3) return 1;
    int *p = counter();
    (*p)++;
    return *global + *counter() + (constexpr int){2};
}
