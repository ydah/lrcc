static_assert(2 + 2 == 5); // expected-error {{static assertion failed}}
int f(void) {
    constexpr int x; // expected-error {{requires an initializer}}
    return 0;
}
