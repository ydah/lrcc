#include <stddef.h>
struct Record {
    int tag;
    union { long whole; struct { int lo, hi; }; };
    int value;
};
static_assert(sizeof(struct Record) == 24);
static_assert(offsetof(struct Record, hi) == 12);
int main(void) {
    struct Record r = {.tag = 1, .whole = 3L << 32, .value = 38};
    return r.tag + r.hi + r.value;
}
