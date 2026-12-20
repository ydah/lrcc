int f(void) {
    int a[2] = {1,2,3}; // expected-error {{excess initializer}}
    return 0;
}
