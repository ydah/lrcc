_Decimal32 d; // expected-error {{unsupported construct: _Decimal32}}
_Decimal64 e; // expected-error {{unsupported construct: _Decimal64}}
_Decimal128 f; // expected-error {{unsupported construct: _Decimal128}}
void test(void) {
    d * 2.0f; // expected-error {{mixed decimal and binary floating operands for *}}
    3.0 - e; // expected-error {{mixed decimal and binary floating operands for -}}
    f < 4.0L; // expected-error {{mixed decimal and binary floating operands for <}}
    1.0 != d; // expected-error {{mixed decimal and binary floating operands for !=}}
    1 ? e : 1.0; // expected-error {{mixed decimal and binary floating operands for ?:}}
    f += 2.0; // expected-error {{mixed decimal and binary floating operands for +=}}
    d * 2;
    d + e;
    f = 2.0;
}
