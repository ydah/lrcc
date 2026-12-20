int; // expected-error {{declaration declares nothing}}
struct EmptyMember { int; }; // expected-error {{member declaration requires a declarator}}
struct Tag;
union Tag *different; // expected-error {{different kind of tag}}
struct [[maybe_unused]] Tag *again; // expected-error {{attribute requires a record definition}}
enum E not_yet; // expected-error {{incomplete enum}}
enum Fixed : int;
enum Fixed { first }; // expected-error {{enum definition requires a fixed base}}
enum Ordinary { named };
enum Ordinary : int; // expected-error {{enum was declared without a fixed base}}
struct Flags { int value:3; } flags;
typeof(flags.value) field; // expected-error {{typeof applied to a bit-field}}
typeof_unqual(flags.value) field2; // expected-error {{typeof applied to a bit-field}}
