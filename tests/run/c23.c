#include <iso646.h>
#include <stdalign.h>
#include <stdnoreturn.h>
#include <stddef.h>
#include <stdint.h>
int main(void) {
    static_assert(sizeof(int8_t) == 1 and sizeof(uint64_t) == 8);
    static_assert(INT32_MAX == 2147483647 and UINTPTR_WIDTH == 64);
    constexpr int answer = 0b10'1010;
    auto n = answer;
    typeof_unqual(n) copy = n;
    nullptr_t zero = nullptr;
    int *p = zero;
    static_assert(sizeof(copy) == 4);
    if (p != nullptr || !true || false) return 1;
    return copy;
}
