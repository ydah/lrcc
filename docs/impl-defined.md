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

## Bit-precise integers and bit-fields

`BITINT_MAXWIDTH` is 4096.
For `_BitInt(N)` types wider than 64 bits, lrcc rounds the storage size up to a multiple of 64 bits and aligns it to 8 bytes.
It stores the least significant 64-bit word first.
Function calls pass values from 65 through 128 bits in two integer registers when available and use memory for larger values or when registers run out.

Integer bit-fields start at the least significant bit.
Plain `int` bit-fields are signed.
lrcc diagnoses bit-fields with atomic types or types that require more than 8 bytes of storage.

## Atomic operations and alignment

Atomic operations on 1, 2, 4, or 8 bytes use x86-64 instructions.
Other sizes use generic atomic functions.
On Linux, lrcc adds `-latomic` when linking.
lrcc strengthens explicit memory orders to `memory_order_seq_cst` and uses strong compare-and-exchange for weak operations.

The maximum alignment supported by `alignas` is 16 bytes.
