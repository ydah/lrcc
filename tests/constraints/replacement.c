#define TIMES(x) ((x) * 2)
#define TIMES(y) ((y) * 2) // expected-error {{incompatible macro redefinition}}
