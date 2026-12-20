thread_local int value;
int *ptr = &value; // expected-error {{initializer is not a constant expression}}
void f(void) {
    extern int value; // expected-error {{inconsistent thread_local}}
}
void conflict(void) {
    extern thread_local float value; // expected-error {{conflicting types for 'value'}}
}
