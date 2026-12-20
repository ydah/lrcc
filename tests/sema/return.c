int missing(void) {
    return; // expected-error {{must return a value}}
}
void excess(void) {
    return 1; // expected-error {{must not return a value}}
}
