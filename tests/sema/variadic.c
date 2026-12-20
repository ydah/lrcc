#include <stdarg.h>

int bad(void) {
    va_list ap;
    va_start(ap); // expected-error {{variadic function}}
    return 0;
}
int bad_type(...) {
    int bad;
    return va_arg(bad, int); // expected-error {{expected va_list}}
}
