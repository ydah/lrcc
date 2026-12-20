int f(int a) {
    int a; // expected-error {{redefinition}}
    break; // expected-error {{break outside}}
    continue; // expected-error {{continue outside}}
    3 = 4; // expected-error {{modifiable lvalue}}
    return x; // expected-error {{undeclared identifier}}
}
