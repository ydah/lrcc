_Atomic(int[3]) a; // expected-error {{invalid atomic type}}
_Atomic(_Atomic(int)) b; // expected-error {{invalid atomic type}}
_Atomic(const int) c; // expected-error {{invalid atomic type}}
constexpr _Atomic int d = 1; // expected-error {{invalid atomic type}}
