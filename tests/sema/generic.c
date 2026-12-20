#include <stddef.h>
struct S { int field; };
int f(int x) {
    _Generic(x, int: 0, signed: 1); // expected-error {{duplicate type}}
    _Generic(x, default: 0, default: 1); // expected-error {{duplicate default}}
    _Generic(x, float: 1); // expected-error {{no matching association}}
    return offsetof(struct S, missing); // expected-error {{unknown member}}
}
