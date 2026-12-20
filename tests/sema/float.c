constexpr float exact = 0.5;
constexpr float lossy = 0.1; // expected-error {{not exactly representable}}
int f(float x) {
    return x % 3; // expected-error {{invalid operands}}
}
