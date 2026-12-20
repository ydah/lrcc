static int i = 2147483647 + 1; // expected-error {{initializer is not a constant expression}}
static long l = 0x7fffffffffffffffL * 3; // expected-error {{initializer is not a constant expression}}
typedef _BitInt(65) S;
static S too_large = ((S)1 << 63) * 2; // expected-error {{initializer is not a constant expression}}
static S too_small = (S)0x10000000000000000uwb - 1; // expected-error {{initializer is not a constant expression}}
static S bad_shift = (S)1 << 65; // expected-error {{initializer is not a constant expression}}
static S bad_mul = (S)0x10000000000000000uwb * -1; // expected-error {{initializer is not a constant expression}}
static S bad_add = (S)0xffffffffffffffffULL + 1; // expected-error {{initializer is not a constant expression}}
static S bad_neg = -(S)0x10000000000000000uwb; // expected-error {{initializer is not a constant expression}}
static S bad_div = (S)0x10000000000000000uwb / -1; // expected-error {{initializer is not a constant expression}}
static S bad_left = (S)1 << 64; // expected-error {{initializer is not a constant expression}}
static _BitInt(5) bad_narrow = 15wb + 15wb; // expected-error {{initializer is not a constant expression}}
static S huge = 0x1p200; // expected-error {{initializer is not a constant expression}}
static S positive = 0x1p64; // expected-error {{initializer is not a constant expression}}
static S negative = -0x1.01p64; // expected-error {{initializer is not a constant expression}}
static unsigned _BitInt(65) under = -1.0; // expected-error {{initializer is not a constant expression}}
