#define J(...) __VA_OPT__(__VA_OPT__(1)) // expected-error {{nested __VA_OPT__}}
