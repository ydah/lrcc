struct Bad {
    short a:17; // expected-error {{invalid bit-field width}}
    int b:0; // expected-error {{invalid bit-field width}}
    float c:1; // expected-error {{invalid bit-field type}}
    _Atomic unsigned d:1; // expected-error {{invalid bit-field type}}
};
struct Flags { int x:2; } f;
void bad(void) {
    &f.x; // expected-error {{cannot take address of a bit-field}}
    sizeof(f.x); // expected-error {{sizeof applied to a bit-field}}
}
