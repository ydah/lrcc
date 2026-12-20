#if __STDC_NO_ATOMICS__ != 1
#error missing feature macro
#endif
_Atomic(int) a; // expected-error {{atomic type specifier requires atomic support}}
_Atomic int b; // expected-error {{atomic qualifier requires atomic support}}
int * _Atomic c; // expected-error {{atomic qualifier requires atomic support}}
