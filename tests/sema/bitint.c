_BitInt(1) narrow; // expected-error {{invalid _BitInt width}}
unsigned _BitInt(0) empty; // expected-error {{invalid _BitInt width}}
_BitInt(65) wide; // expected-error {{invalid _BitInt width}}
