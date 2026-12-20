thread_local int value;
int *ptr = &value; // expected-error {{initializer is not a constant expression}}
void f(void) {
    extern int value; // expected-error {{inconsistent thread_local}}
}
void conflict(void) {
    extern thread_local float value; // expected-error {{conflicting types for 'value'}}
}
int literals(int x) {
    (thread_local int){1}; // expected-error {{thread_local requires static or extern}}
    (static thread_local int){x}; // expected-error {{initializer is not a constant expression}}
    return x;
}
