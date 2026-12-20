struct Item { int value; };
void invalid(int *p, struct Item s, int n) {
    p = 42; // expected-error {{implicit pointer conversion}}
    n = p; // expected-error {{implicit pointer conversion}}
    (double)p; // expected-error {{invalid cast between pointer and floating type}}
    (int *)1.0; // expected-error {{invalid cast between pointer and floating type}}
    s ? 1 : 0; // expected-error {{expected a scalar condition}}
    (int[n]){}; // expected-error {{compound literal cannot have variable length}}
    (extern int){1}; // expected-error {{invalid storage class for compound literal}}
}
