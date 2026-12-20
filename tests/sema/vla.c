int n;
int bad[n]; // expected-error {{variably modified type at file scope}}
void f(int n) {
    goto skip; // expected-error {{jump into scope of variably modified type}}
    int a[n];
skip:
    static int b[n]; // expected-error {{variable length array requires automatic storage}}
    int c[n] = {1}; // expected-error {{variable length array requires empty initializer}}
    int d[0]; // expected-error {{invalid array size}}
    int e[2.0]; // expected-error {{array size must have integer type}}
    struct S { int x; int arr[n]; }; // expected-error {{invalid member declaration}}
    switch (n) {
        typedef int Row[n];
        case 2: break; // expected-error {{jump into scope of variably modified type}}
        default: break; // expected-error {{jump into scope of variably modified type}}
    }
}
void bad_parameter(int [*]) {} // expected-error {{[*] outside function prototype}}
void bad_init(int n) {
    int arr[][n] = {{1}}; // expected-error {{object has incomplete type}}
}
void sibling_scope(int n) {
    {
        int (*p)[n];
        goto outer; // expected-error {{jump into scope of variably modified type}}
    }
    {
        int (*q)[n];
outer:
        ;
    }
}
typedef int Row[n]; // expected-error {{variably modified type at file scope}}
