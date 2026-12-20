int invalid_return(void)[4]; // expected-error {{invalid function return type}}
int named(void x) { return 0; } // expected-error {{void must be the only unnamed parameter}} expected-error {{object has incomplete type}}
int f(int n) {
    enum A { value = n }; // expected-error {{expected an integer constant expression}}
    enum B : float { b }; // expected-error {{invalid enum base}}
    int a[2] = {[n] = 1}; // expected-error {{expected an integer constant expression}}
    struct S { int x; } item = {.y = 1}; // expected-error {{unknown member}}
    enum C { increment = ++n }; // expected-error {{expected an integer constant expression}}
    switch (1.5) {} // expected-error {{switch requires an integer}}
    case 1: ; // expected-error {{outside switch}}
    label: ;
    label: ; // expected-error {{duplicate label}}
    return n;
}
int wrong_result(void)[3] { return 3; } // expected-error {{invalid function return type}}
static int duplicate = 0;
static int duplicate = 42; // expected-error {{redefinition}}
struct Incomplete;
int def(struct Incomplete x) { // expected-error {{unsupported construct: param}} expected-error {{object has incomplete type}}
    return 0;
}
void objects(int n) {
    (struct Incomplete){}; // expected-error {{object has incomplete type}}
    constexpr int not_const = n; // expected-error {{initializer is not a constant expression}}
}
