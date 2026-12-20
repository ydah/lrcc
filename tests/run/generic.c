#include <stddef.h>
struct Header { int a; char bytes[8]; };
struct Pair { char tag; struct Header header; };
static_assert(offsetof(struct Pair, header.bytes[2]) == 10);
int main(void) {
    int x = 0;
    int arr[3];
    _Generic(x++, int: x, default: arr[0]) = 40;
    int y = _Generic(arr, int *: 2, default: ++x);
    if (x != 40) return 1;
    return _Generic(1.0, int: 0, double: x + y);
}
