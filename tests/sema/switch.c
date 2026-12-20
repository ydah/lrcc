int f(int x) {
    switch (x) {
    case 1: return 2;
    case 1: return 3; // expected-error {{duplicate case}}
    }
    goto missing; // expected-error {{undefined label}}
}
