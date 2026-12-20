#include <stdarg.h>

static int sum(...) {
    va_list ap;
    va_start(ap);
    int count = va_arg(ap, int);
    int total = 0;
    for (int i = 0; i < count; i++) total += va_arg(ap, int);
    va_end(ap);
    return total;
}

static double next(va_list args) {
    return va_arg(args, double);
}

static double mixed(int n, double base, ...) {
    va_list ap, copy;
    va_start(ap, base);
    va_copy(copy, ap);
    if (va_arg(copy, int) != 1 || next(copy) != 0.5) return 0;
    va_end(copy);
    for (int i = 0; i < n; ++i) {
        base += va_arg(ap, int);
        base += next(ap);
    }
    va_end(ap);
    return base;
}

int main(void) {
    if (sum(8, 1, 2, 3, 4, 5, 6, 7, 8) != 36) return 1;
    return mixed(8, 2, 1, 0.5f, 2, 0.5, 3, 0.5, 4, 0.5, 5, 0.5, 6, 0.5, 7, 0.5, 8, 0.5);
}
