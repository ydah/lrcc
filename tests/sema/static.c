int data[4];
int index;
int *a = &data[index]; // expected-error {{initializer is not a constant expression}}
int *b = a; // expected-error {{initializer is not a constant expression}}
int *c = data + index; // expected-error {{initializer is not a constant expression}}
void g(int x) {
    static int *bad = &x; // expected-error {{initializer is not a constant expression}}
    static int bad2 = x; // expected-error {{initializer is not a constant expression}}
}
