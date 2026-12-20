void check(void) {
    struct S { int i; } s;
    if (s) {} // expected-error {{expected a scalar condition}}
    while (s) {} // expected-error {{expected a scalar condition}}
    do {} while ((void)0); // expected-error {{expected a scalar condition}}
    for (; s;) {} // expected-error {{expected a scalar condition}}
}
