struct Record { int tag : 3; };
int f(struct Record *p) {
    return p->tag; // expected-error {{unsupported}}
}
int g(double x) { // expected-error {{unsupported}}
    return 0;
}
