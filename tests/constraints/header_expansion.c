#define HEADER 42
#if __has_include(HEADER) // expected-error {{expected header name}}
#endif
