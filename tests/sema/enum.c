enum Tiny : unsigned char { too_big = 256 }; // expected-error {{enumerator out of range}}
enum Other : unsigned int;
enum Other : short { one }; // expected-error {{conflicting enum base}}
