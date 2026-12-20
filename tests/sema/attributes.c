[[typo]] int object; // expected-error {{unknown standard attribute}}
[[nodiscard]] int data; // expected-error {{invalid target for nodiscard}}
[[nodiscard(42)]] int f(void); // expected-error {{nodiscard requires a string literal}}
[[maybe_unused()]] int other; // expected-error {{maybe_unused takes no arguments}}
[[deprecated(1)]] int old; // expected-error {{deprecated requires a string literal}}
[[noreturn]] int (*ptr)(void); // expected-error {{invalid target for noreturn}}
[[_Noreturn(0)]] void stop(void); // expected-error {{_Noreturn takes no arguments}}
int g(void) [[maybe_unused]]; // expected-error {{invalid target for maybe_unused}}
int h(void) [[reproducible(0)]]; // expected-error {{reproducible takes no arguments}}
int i [[unsequenced]]; // expected-error {{invalid target for unsequenced}}
void test(int n) {
    [[deprecated]] done: ; // expected-error {{invalid target for deprecated}}
    [[fallthrough]]; // expected-error {{fallthrough must precede}}
    switch (n) {
    case 1:
        [[fallthrough]]; // expected-error {{fallthrough must precede}}
        ++n;
    case 2:
        do { [[fallthrough]]; } while (0); // expected-error {{fallthrough must precede}}
    case 3:
        [[fallthrough(0)]]; // expected-error {{fallthrough takes no arguments}}
    default:
        [[fallthrough]]; // expected-error {{fallthrough must precede}}
    }
}
