typedef unsigned long Size;
static int hidden = 5 * 8;
int count;
extern int count;
int count;
enum E : unsigned { ZERO, ANSWER = 42, AFTER };
static_assert(sizeof(Size) == 8);
static_assert(AFTER == 43);
static int *address(void) {
    return &count;
}
int main(void) {
    constexpr int value = 2;
    *address() = value;
    return hidden + count == ANSWER ? ANSWER : 1;
}
