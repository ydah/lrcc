struct Item { int value; };
struct Incomplete;
void invalid(int i, float x, int *p, struct Item s) {
    i[0]; // expected-error {{expected a pointer}}
    i(); // expected-error {{called object is not a function}}
    s.unknown; // expected-error {{unknown member}}
    (&s)->missing; // expected-error {{unknown member}}
    (i+1)++; // expected-error {{modifiable lvalue}}
    ++(i+1); // expected-error {{modifiable lvalue}}
    &(i+1); // expected-error {{expected an lvalue}}
    *i; // expected-error {{expected a pointer}}
    ~x; // expected-error {{invalid operand for ~}}
    sizeof(struct Incomplete); // expected-error {{incomplete type}}
    (int)s; // expected-error {{invalid cast involving a record}}
    i - p; // expected-error {{invalid operands for pointer arithmetic}}
    i << x; // expected-error {{invalid operands for floating-point operation}}
    s < s; // expected-error {{invalid record operands}}
    s == s; // expected-error {{invalid record operands}}
    i & x; // expected-error {{invalid operands for floating-point operation}}
    i ^ x; // expected-error {{invalid operands for floating-point operation}}
    i | x; // expected-error {{invalid operands for floating-point operation}}
    s && i; // expected-error {{invalid record operands}}
    i || s; // expected-error {{invalid record operands}}
    i ? s : i; // expected-error {{incompatible record types}}
    p += p; // expected-error {{invalid operands for pointer arithmetic}}
    x %= i; // expected-error {{invalid operands for floating-point operation}}
    (int[1]){1,2}; // expected-error {{excess initializer}}
}
