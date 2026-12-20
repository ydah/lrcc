int f(float _Complex a) {
    return a < 1; // expected-error {{invalid operands for complex comparison}}
}
double _Complex _Complex b; // expected-error {{invalid type specifiers}}
