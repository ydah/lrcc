int f(float _Complex a) {
    return a < 1; // expected-error {{invalid operands for complex comparison}}
}
double _Complex _Complex b; // expected-error {{invalid type specifiers}}
void invalid(double _Complex z, int *p) {
    z++; // expected-error {{increment or decrement requires a real or pointer operand}}
    --z; // expected-error {{increment or decrement requires a real or pointer operand}}
    p + z; // expected-error {{invalid operands for pointer arithmetic}}
    p[z]; // expected-error {{subscript must have integer type}}
}
