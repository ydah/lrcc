static_assert( // expected-error {{static assertion failed}}
#embed "empty-resource.c" limit(0) if_empty(0)
);
