struct Empty { int values[]; }; // expected-error {{invalid member}}
struct Middle { int n; int values[]; int x; }; // expected-error {{invalid member}}
union Bad { int n; int values[]; }; // expected-error {{invalid member}}
struct Incomplete;
struct Outer { int n; struct Incomplete x; }; // expected-error {{invalid member}}
int callback(int (*f)(int));
int callback(int (*f)(double)); // expected-error {{conflicting types}}
struct Recursive { int n; struct Recursive child; }; // expected-error {{invalid member}}
struct Duplicate { int a; union { int a; long b; }; }; // expected-error {{duplicate member}}
