#include <stddef.h>
struct S {
    char head;
    alignas(16) int value;
};
static_assert(alignof(struct S) == 16);
static_assert(sizeof(struct S) == 32);
static_assert(offsetof(struct S, value) == 16);
alignas(0) alignas(2) alignas(16) int global;
int main(void) {
    int padding = 7;
    alignas(struct S) int local = 35;
    static alignas(16) char small;
    struct S s = {.value = local};
    int *p = &(alignas(16) int){padding};
    if (((unsigned long)&global | (unsigned long)&local | (unsigned long)p |
         (unsigned long)&s.value | (unsigned long)&small) % 16) return 1;
    return *p + s.value;
}
