# Implementation-defined behavior in lrcc

This document covers the behavior implemented and tested on x86-64 Linux.
Coverage of Annex J.3 of [N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf) is incomplete.

## Characters and integers

- A byte has 8 bits. Plain `char` is signed.
- `short` has 16 bits, `int` has 32, and `long` and `long long` each have 64. Pointers are 64 bits wide.
- Signed integers use two's complement. Conversion to a narrower signed integer type keeps the low bits and interprets them as a signed value in the destination type.
- Right shifts of negative signed integers fill the high bits with the sign bit.

## Preprocessing

`#include "file"` searches the directory of the including file first, then directories specified by `-iquote`.
It then follows the same search order as `#include <file>`.

1. Directories specified by `-I`
2. Directories specified by `-isystem`
3. Headers bundled with lrcc
4. `/usr/local/include`, `/usr/include/x86_64-linux-gnu`, and `/usr/include`
5. Directories specified by `-idirafter`

`-nostdinc` skips steps 3 and 4.
