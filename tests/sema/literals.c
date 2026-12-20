int bad(void) {
    u8'ab'; // expected-error {{expected a single character}}
    1uwbz; // expected-error {{invalid integer suffix}}
    18446744073709551616ULL; // expected-error {{invalid integer constant}}
    0x1.0p0df; // expected-error {{invalid or unsupported floating constant}}
    return 0;
}
