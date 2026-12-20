_Atomic(int[3]) a; // expected-error {{invalid atomic type}}
_Atomic(_Atomic(int)) b; // expected-error {{invalid atomic type}}
_Atomic(const int) c; // expected-error {{invalid atomic type}}
constexpr _Atomic int d = 1; // expected-error {{invalid atomic type}}

int check(_Atomic int *p) {
    __atomic_load_n(42, 0); // expected-error {{expected pointer to atomic object}}
    __atomic_store_n(p, 1); // expected-error {{wrong number of arguments}}
    __atomic_compare_exchange_n(p, 0, 1, 0, 5, 5); // expected-error {{expected pointer to non-atomic value}}
    return 0;
}

void bad(_Atomic int *p, int *expected) {
    __atomic_load_n(p, 3); // expected-error {{invalid memory order}}
    __atomic_store_n(p, 1, 2); // expected-error {{invalid memory order}}
    __atomic_compare_exchange_n(p, expected, 1, 0, 5, 4); // expected-error {{invalid memory order}}
    __atomic_thread_fence(6); // expected-error {{invalid memory order}}
    __atomic_store_n(p, (void)1, 5); // expected-error {{invalid atomic value}}
}
typedef int Array[3];
_Atomic Array x; // expected-error {{invalid atomic type}}
