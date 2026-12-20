unsigned signed int a; // expected-error {{invalid type specifiers}}
int char b; // expected-error {{invalid type specifiers}}
unsigned double c; // expected-error {{invalid type specifiers}}
long long long d; // expected-error {{invalid type specifiers}}
short long e; // expected-error {{invalid type specifiers}}
_Decimal64 f; // expected-error {{_Decimal64}}
double _Complex g; // expected-error {{unsupported construct: _Complex}}
restrict int h; // expected-error {{invalid restrict qualification}}
int (*restrict callback)(int); // expected-error {{invalid restrict qualification}}
extern static int x; // expected-error {{invalid storage class}}
auto int y = 1; // expected-error {{auto requires type inference}}
register int z; // expected-error {{register at file scope}}
static missing = 2; // expected-error {{type inference requires auto}}
inline int data; // expected-error {{function specifier on a non-function}}
inline int main(void); // expected-error {{function specifier on main}}
int wrong {} // expected-error {{expected a function declarator}}
constexpr int bad(void) { return 1; } // expected-error {{invalid function storage class}}
thread_local int thread(void); // expected-error {{invalid function storage class}}
extern thread_local int shared;
extern int shared; // expected-error {{inconsistent thread_local}}
int parameter(static int n); // expected-error {{invalid parameter storage class}}
int block(void) {
    thread_local int local; // expected-error {{thread_local requires static or extern}}
    extern int value = 2; // expected-error {{block-scope extern cannot have an initializer}}
    return 0;
}
static int hidden;
inline int inline_f(void) {
    return hidden; // expected-error {{external inline definition}}
}
inline int inline_g(void) {
    static int counter; // expected-error {{external inline definition}}
    return counter;
}
