alignas(8) typedef int T; // expected-error {{invalid alignment context}}
alignas(int) int f(void); // expected-error {{invalid alignment context}}
struct F { alignas(4) int a:2; }; // expected-error {{invalid alignment context}}
alignas(3) int data; // expected-error {{invalid alignment value}}
alignas(32) int over; // expected-error {{extended alignment is not supported}}
alignas(2) int weak; // expected-error {{alignment would weaken natural alignment}}
void g(alignas(4) int n); // expected-error {{invalid alignment context}}
void bad(int n) {
    alignas(n) int array; // expected-error {{expected an integer constant expression}}
    alignas(16) register int r; // expected-error {{invalid alignment context}}
    sizeof(alignas(16) int); // expected-error {{invalid alignment context}}
}
alignas(4) auto word = 42UL; // expected-error {{alignment would weaken natural alignment}}
