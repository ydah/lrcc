int bad(void) {
    u8'ab'; // expected-error {{expected a single character}}
    1uwbz; // expected-error {{invalid integer suffix}}
    18446744073709551616ULL; // expected-error {{invalid integer constant}}
    0x1.0p0df; // expected-error {{invalid or unsupported floating constant}}
    return 0;
}
void escapes(void) {
    '\400'; // expected-error {{escape sequence out of range}}
    u8'\x100000000'; // expected-error {{escape sequence out of range}}
    "\x100"; // expected-error {{escape sequence out of range}}
    u8"a" "b" L"c"; // expected-error {{incompatible string literal prefixes}}
    u"a" U"b"; // expected-error {{incompatible string literal prefixes}}
}
