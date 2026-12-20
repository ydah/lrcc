struct A { int x; };
struct B { int x; };
int f(struct A a, struct B b) {
    a = b; // expected-error {{incompatible record}}
    return 0;
}
