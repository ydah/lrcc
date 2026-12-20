void object; // expected-error {{object has incomplete type}}
char bytes[2] = "a";
extern char bytes[20]; // expected-error {{conflicting types}}
int one(int);
int none();
int f(void *p, int *q) {
    int x = *p; // expected-error {{incomplete type}}
    q + q; // expected-error {{invalid operands}}
    one(); // expected-error {{wrong number of arguments}}
    none(x); // expected-error {{wrong number of arguments}}
    return 0;
}
int qualified(const void) { // expected-error {{void parameter may not be qualified}}
    return 1;
}
