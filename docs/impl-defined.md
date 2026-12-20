# Implementation-defined behavior in lrcc

## J.3.1 Scope and conventions

This document describes lrcc's behavior on x86-64 Linux following Annex J.3 of [N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf).
The numbers correspond to the entries in the original list.
The [inventory](../spec/impl-defined.yml) identifies which component determines the behavior, using `compiler` for lrcc, `target` for the machine and ABI, `runtime` for the OS and libraries, and `unsupported` for entries that depend on unavailable features.

Library behavior assumes Linux with glibc 2.41.
lrcc does not bundle libc or libm, so results can vary when linking against another runtime.
Darwin behavior is covered only where explicitly mentioned.
The numbering covers every entry. It implies neither certification of conformance nor exhaustive testing of library functions.

## J.3.2 Translation

- J.3.2(1) Ordinary diagnostics go to standard error as colon-separated fields in the order file name, line, column, `error` or `warning`, and message.
  `-Werror` treats warnings as errors, and `-verify` compares diagnostics with expectations in the source.
- J.3.2(2) For runs of whitespace other than newlines, lrcc records only whether whitespace separates two tokens. It discards the original counts and distinctions between spaces and tabs.

## J.3.3 Environment

- J.3.3(1) lrcc reads UTF-8 bytes directly without transcoding other encodings.
- J.3.3(2) `-ffreestanding` sets `__STDC_HOSTED__` to 0 and leaves the name and type of the startup function unspecified.
  To use custom startup code, link the generated objects with the linker for that environment.
- J.3.3(3) Custom startup code determines what happens when control returns to it.
  lrcc provides no freestanding termination routine.
- J.3.3(4) Linux supports `int main(void)` and `int main(int, char **)`. The glibc startup code also passes an environment vector as the third argument, `char **envp`.
- J.3.3(5) On Linux, the argument strings contain the bytes the caller supplied to `execve`.
  `argv[0]` usually holds the program name and need not be an absolute path to the executable.
- J.3.3(6) Interactive devices include terminals and pseudoterminals. glibc checks the terminal attributes of the file descriptor.
- J.3.3(7) lrcc places no restriction on creating threads.
  The runtime must provide a stack and thread-local storage for each thread.
- J.3.3(8) Signal numbers and default actions follow the [Linux signal table](https://man7.org/linux/man-pages/man7/signal.7.html) for x86-64. Actions include termination, core dump, ignore, stop, and continue.
  Applications cannot use the real-time signals reserved by the glibc threading implementation.
- J.3.3(9) On Linux, accessing memory beyond a mapping can raise `SIGBUS`, and a trap instruction can raise `SIGTRAP`.
  lrcc defines no additional signals.
- J.3.3(10) lrcc does not set `SIG_IGN` at startup.
  Linux preserves ignored signal dispositions inherited from the caller.
- J.3.3(11) Environment variable names consist of the bytes before the first `=` and are case-sensitive. The glibc functions `setenv`, `unsetenv`, and `putenv` can modify the environment.
- J.3.3(12) [The glibc system function](https://man7.org/linux/man-pages/man3/system.3.html) runs `/bin/sh` in a child process to interpret the command string and waits for it to finish.

## J.3.4 Identifiers

- J.3.4(1) lrcc accepts bytes from 0x80 upward in identifiers and converts `\uNNNN` and `\UNNNNNNNN` to UTF-8 before comparing spellings.
  Universal character names can denote code points from U+00A0 through U+10FFFF, excluding surrogates.
  lrcc does not fully validate or normalize Unicode identifiers in the input byte stream.
- J.3.4(2) All bytes of internal and external names are significant. lrcc does not truncate names to a fixed prefix.

## J.3.5 Characters

- J.3.5(1) `CHAR_BIT` is 8.
- J.3.5(2) Basic characters have ASCII values. Ordinary string literals represent non-ASCII characters as UTF-8 bytes.
- J.3.5(3) The values of `\a`, `\b`, `\f`, `\n`, `\r`, `\t`, and `\v` are 7, 8, 12, 10, 13, 9, and 11, respectively.
- J.3.5(4) A single byte is read as a signed 8-bit value.
  For example, 0xFF represents -1.
- J.3.5(5) `char` has the same range and representation as `signed char`.
- J.3.5(6) An ordinary character constant converts a signed byte to `int`. A `u8` character constant uses the unsigned value.
  Ordinary and `u8` strings end with a zero byte.
- J.3.5(7) Code generation for literals with the prefixes `L`, `u`, or `U` is unsupported.
- J.3.5(8) Character and string literals preserve ordinary source bytes and translate escapes to their values.
  The rules for universal character names in identifiers do not apply here.
- J.3.5(9) An ordinary character constant must decode to exactly one byte.
  lrcc has no extension that packs `'ab'` into an integer.
- J.3.5(10) lrcc diagnoses wide character constants and assigns no value to constants with multiple or unrepresentable characters.
- J.3.5(11) lrcc performs no conversion of wide character constants and consults no locale for them.
- J.3.5(12) lrcc performs no encoding conversion of wide strings and specifies no translation-time locale for them.
- J.3.5(13) Numeric escapes greater than 255 are errors.
  lrcc does not substitute replacement characters for ordinary non-ASCII bytes.
- J.3.5(14) The bundled `<stddef.h>` defines `wchar_t` as a 32-bit `int`.
  On Linux, glibc uses Unicode code points.
  lrcc itself does not predefine `__STDC_ISO_10646__`.

## J.3.6 Integers

- J.3.6(1) GNU mode provides `__int128` and `unsigned __int128` as 128-bit integers with 16-byte alignment.
  In C23, `BITINT_MAXWIDTH` limits `_BitInt(N)` to 4096 bits.
- J.3.6(2) In GNU mode, `__int128` and its unsigned counterpart have the same rank, above the standard 64-bit integer types. Operations use the same width as `_BitInt(128)`.
- J.3.6(3) Conversion to an N-bit signed type keeps the low N bits and interprets them as two's complement.
  This conversion raises no signal.
- J.3.6(4) Bitwise operations use the two's complement representation. Right shifts of negative signed integers fill the high bits with the sign bit.

## J.3.7 Floating point

- J.3.7(1) Basic operations use SSE for `float` and `double` and x87 for `long double`. The respective significand precisions are 24, 53, and 64 bits.
  Each component of a complex number uses the precision of the corresponding real type.
  The [accuracy of glibc math functions](https://www.gnu.org/software/libc/manual/html_node/Errors-in-Math-Functions.html) varies by function and type. There is no single error bound.
- J.3.7(2) Input, output, and numeric conversion use glibc functions.
  A round trip through decimal text requires 9, 17, and 21 significant digits for `float`, `double`, and `long double`, respectively.
- J.3.7(3) `FLT_ROUNDS` is fixed at 1, denoting the default round-to-nearest mode. lrcc defines no additional values.
- J.3.7(4) `FLT_EVAL_METHOD` is 0. Expressions use the format of their type.
  lrcc uses no negative extension values.
- J.3.7(5) lrcc leaves `DEC_EVAL_METHOD` undefined because decimal floating types are unavailable.
- J.3.7(6) `_Decimal32`, `_Decimal64`, and `_Decimal128` are unsupported.
  lrcc distinguishes these types when diagnosing invalid mixed operations but cannot generate their values.
- J.3.7(7) Conversion instructions default to the nearest representable value, breaking ties in favor of an even significand.
- J.3.7(8) SSE or x87 rounds to the destination precision.
  The default is round to nearest, ties to even.
- J.3.7(9) At translation time, the host's `strtof`, `strtod`, and `strtold` convert directly to the target type.
  The default is round to nearest, ties to even.
- J.3.7(10) Multiplication and addition are evaluated separately without contraction into a fused multiply-add.
- J.3.7(11) The default behavior corresponds to `FENV_ACCESS` set to `OFF`.
  Preprocessing discards the setting, so changes in the source have no effect on code generation.
- J.3.7(12) lrcc adds no exceptions, rounding modes, environments, classifications, or macros of its own.
  The target's `<fenv.h>` and `<math.h>` define the available constants.
- J.3.7(13) `FP_CONTRACT` behaves as if fixed at `OFF`. Setting it to `ON` does not enable contraction.

## J.3.8 Arrays and pointers

- J.3.8(1) Pointer conversions use the 64-bit address and discard high bits when converting to a narrower integer.
  Conversion from an integer uses the low 64 bits after sign or zero extension. Zero becomes a null pointer.
- J.3.8(2) Pointer subtraction returns the distance in elements as a signed 64-bit `ptrdiff_t` (`long`).

## J.3.9 Hints

- J.3.9(1) `register` does not reserve a register.
  At `-O1`, live intervals determine register allocation.
- J.3.9(2) lrcc uses `inline` to check constraints on declarations and definitions.
  It does not expand function bodies at call sites.

## J.3.10 Structures, unions, enumerations, and bit-fields

- J.3.10(1) Plain `int` bit-fields are signed.
- J.3.10(2) Permitted types include `char`, `short`, `long`, `long long`, their signed and unsigned variants, and enumerations with integer underlying types.
  lrcc diagnoses types that require more than 8 bytes of storage.
- J.3.10(3) Atomic bit-fields are errors.
- J.3.10(4) Bit-fields do not cross the storage unit boundary of the declared type.
  A field that does not fit in the remaining bits or has width zero advances to the next boundary.
- J.3.10(5) Allocation starts at the least significant bit of each storage unit.
- J.3.10(6) Each structure member occupies the first position that satisfies its natural alignment or a valid, stricter `alignas` requirement.
  Union members share the same starting address. The overall size rounds up to a multiple of the strictest alignment.
  In GNU mode, `packed` and `aligned` can change the alignment of ordinary members.
- J.3.10(7) The underlying type starts at `int`. Nonnegative values above `INT_MAX` use `unsigned int`, larger ranges or mixtures with negative values use `long`, and nonnegative values above `LONG_MAX` use `unsigned long`.
  lrcc diagnoses a mixture of negative values and values above `LONG_MAX`.

## J.3.11 Type qualifiers

- J.3.11(1) Evaluating a volatile scalar reads memory, and assigning to it writes memory. Even a read whose result is unused is retained.
  Taking the address alone does not read the value.
  `volatile` provides no synchronization between threads.

## J.3.12 Preprocessing directives

- J.3.12(1) No position within `#pragma` receives special treatment for header names.
- J.3.12(2) The bytes between the delimiters form the file name. Absolute paths are opened as given.
  Relative paths are joined to each search directory with `/`.
- J.3.12(3) In `#if`, a character constant is evaluated as an unsigned byte. For ASCII, its value matches that in an ordinary expression.
  For example, `'\xFF'` has value 255 in `#if` and -1 in an ordinary expression.
- J.3.12(4) A single-character constant in `#if` cannot itself have a negative value.
- J.3.12(5) The search order is `-I`, `-isystem`, bundled headers, `/usr/local/include`, `/usr/include/x86_64-linux-gnu`, `/usr/include`, then `-idirafter`.
  `-nostdinc` omits the bundled headers and the three default directories.
- J.3.12(6) The directory of the including file comes first, followed by `-iquote` directories and then the angle-bracket search.
- J.3.12(7) After macro expansion, lrcc uses the contents of a quoted token or angle brackets. For separate angle-bracket tokens, it joins the inner token spellings according to the whitespace between them.
- J.3.12(8) Up to 200 levels of inclusion may be active at once, excluding the main source file.
- J.3.12(9) Stringization with `#` also doubles the backslash introducing a universal character name inside a character constant or string literal.
- J.3.12(10) `#pragma once` records a resolved path and skips subsequent inclusions with the same path spelling.
  Other pragmas are ignored.
- J.3.12(11) Normally, `__DATE__` and `__TIME__` come from local time.
  If `localtime` fails, lrcc leaves both macros undefined without supplying fallback strings.

## J.3.13 Library functions

- J.3.13(1) The bundled [headers](../include/) and wide integer helpers in `liblrcc.a` are available.
  lrcc provides no freestanding implementation of services such as file I/O or threads.
- J.3.13(2) On failure, glibc's `assert` writes the program name, file name, line number, function name, and expression text to standard error and calls `abort`.
  With `NDEBUG` defined, the expression is not evaluated.
- J.3.13(3) On x86-64, glibc defines `fexcept_t` as `unsigned short` and represents the requested exceptions with `FE_*` bits.
- J.3.13(4) In the tested glibc, calling `feraiseexcept` with only `FE_OVERFLOW` or only `FE_UNDERFLOW` did not also raise `FE_INEXACT`.
- J.3.13(5) In glibc, `POSIX` is an alias for `C`.
  Other installed locale names and aliases are available. Run `locale -a` to list them.
- J.3.13(6) Since `FLT_EVAL_METHOD` is 0, the rules for negative values do not apply.
  The target's `<math.h>` defines `float_t` and `double_t` as `float` and `double`, respectively.
- J.3.13(7) Decimal floating point is unavailable, so there is no choice of types for `_Decimal32_t` or `_Decimal64_t`.
- J.3.13(8) Each function's domain follows glibc's libm.
  lrcc inserts no additional input checks.
- J.3.13(9) For real arguments, glibc usually returns NaN on a domain error and an appropriately signed infinity at a pole. The function determines how it sets `errno` and raises floating-point exceptions.
- J.3.13(10) On underflow, glibc's libm returns a rounded subnormal value or signed zero.
  Tiny, inexact results raise `FE_UNDERFLOW`. Range errors that round to zero usually set `errno` to `ERANGE`.
  For nonzero results, the function determines whether to set `errno`.
- J.3.13(11) If the dividend is not NaN and the divisor is zero, `fmod` reports a domain error and returns NaN.
- J.3.13(12) If the dividend is not NaN and the divisor is zero, `remainder` reports a domain error and returns NaN.
- J.3.13(13) [remquo](https://man7.org/linux/man-pages/man3/remquo.3.html) reports the sign and low three bits of the quotient.
  Tests with `double` quotients from 1 through 20 confirmed that the reported value wraps every eight steps.
- J.3.13(14) If the dividend is not NaN and the divisor is zero, `remquo` reports a domain error and returns NaN. The quotient output cannot be used.
- J.3.13(15) The default BSD semantics of glibc's `signal` retain the handler and block the same signal during handling.
  When feature selection macros select System V semantics, the disposition reverts to the default before the handler runs.
  Use `sigaction` to specify the behavior explicitly.
- J.3.13(16) `__STDC_ENDIAN_NATIVE__` equals `__STDC_ENDIAN_LITTLE__`, which is 1234. There are no mixed-endian targets.
- J.3.13(17) The bundled `<stddef.h>` defines `NULL` as `((void *)0)`.
- J.3.13(18) The last line of a text stream need not end in a newline.
- J.3.13(19) Spaces written immediately before a newline can be read back unchanged.
- J.3.13(20) No null characters are appended to binary output.
- J.3.13(21) With [glibc's fopen](https://man7.org/linux/man-pages/man3/fopen.3.html), `a` starts at the end of the file and `a+` starts reading at the beginning. Both write at the end.
- J.3.13(22) Overwriting data in update mode preserves the data that follows.
  Opening an existing file with `w` or `w+` truncates it immediately.
- J.3.13(23) By default, regular files are fully buffered, standard output connected to a terminal is line buffered, and standard error is unbuffered.
  Use `setvbuf` to specify buffering explicitly.
- J.3.13(24) Regular files can have length zero.
- J.3.13(25) Linux excludes null bytes and `/` from individual file name components.
  The `/` character separates components. Length limits and other restrictions depend on the file system.
- J.3.13(26) The same regular file can be open multiple times concurrently.
  Each stream has its own buffer.
- J.3.13(27) Byte I/O performs no transcoding.
  Wide I/O uses the `LC_CTYPE` setting in effect when the stream becomes wide-oriented.
- J.3.13(28) Removing a regular file unlinks its name. Open descriptors can still access the file.
- J.3.13(29) Within one file system, renaming over an existing destination replaces it atomically when permitted.
  Incompatible file types and nonempty destination directories are examples of failure cases.
- J.3.13(30) glibc's `tmpfile` leaves no name behind. The file is released when the last reference closes, even after abnormal termination.
  This does not apply to temporary files you name yourself.
- J.3.13(31) With glibc, a null file name passed to `freopen` reopens the same file.
  The operation requires permission for the new mode and fails if the file cannot be reopened.
- J.3.13(32) The usual spellings are `inf` and `nan`, or `INF` and `NAN` for uppercase conversions.
  A sign may appear. The NaN payload is omitted.
- J.3.13(33) In glibc, `%p` prints non-null pointers in hexadecimal with a `0x` prefix and null pointers as `(nil)`.
- J.3.13(34) In a `%[` scanset, `-` denotes an inclusive range when the adjacent characters are in ascending order. At the start or end of the set it is literal.
- J.3.13(35) For input, glibc's `%p` reads a hexadecimal address and accepts `(nil)` as a null pointer.
- J.3.13(36) File positioning errors set `errno` according to the cause.
  Examples include `ESPIPE` for a nonseekable pipe and `EOVERFLOW` for a result outside the range of its type.
- J.3.13(37) [glibc's strtod family](https://man7.org/linux/man-pages/man3/strtod.3.html) parses the number in `nan(...)` with automatic base detection and uses the low bits that fit in the significand payload.
  Nonnumeric spellings yield the default NaN.
- J.3.13(38) In glibc, underflow during conversion sets `errno` to `ERANGE`.
  An exactly representable subnormal value is a separate case.
- J.3.13(39) No decimal floating-point string conversion functions are available, so no NaN payload interpretation applies.
- J.3.13(40) Decimal floating-point string conversions are unsupported and have no `errno` convention.
- J.3.13(41) With [glibc's allocator](https://man7.org/linux/man-pages/man3/malloc.3.html), successful calls to `malloc(0)`, zero-size `calloc`, and zero-size `aligned_alloc` with a valid alignment return a non-null pointer that can be freed.
  `realloc(NULL, 0)` behaves like `malloc(0)`.
  C23 programs cannot rely on `realloc(p, 0)` for a non-null pointer.
  The tested glibc freed the allocation and returned a null pointer.
- J.3.13(42) `abort` and `_Exit` normally leave pending standard I/O buffers unflushed.
  At process termination, the kernel closes file descriptors and releases unnamed temporary files with no remaining references.
- J.3.13(43) On normal termination via `exit`, `_Exit`, or `quick_exit`, the parent receives the low eight bits of the argument as the exit status.
  `abort` normally results in termination by `SIGABRT`.
- J.3.13(44) With a command argument, `system` returns the shell's wait status, -1 if creating or waiting for the child fails, or the wait status corresponding to exit code 127 if the shell cannot start.
- J.3.13(45) In glibc, `mblen`, `mbtowc`, and `wctomb` each have shared internal state that starts in the initial conversion state.
  New threads receive no private copy.
- J.3.13(46) Concurrent calls to functions that share internal state can interfere with one another.
  For functions that accept a state argument, pass a separate `mbstate_t` for each thread.
- J.3.13(47) On x86-64, glibc uses signed 64-bit types for `clock_t` and `time_t`.
  The former counts microseconds and the latter seconds. Actual resolution depends on the clock.
- J.3.13(48) glibc follows the time zone rules selected by `TZ` or, when unset, usually by `/etc/localtime`.
- J.3.13(49) The tested glibc 2.41 `<time.h>` provides neither `TIME_MONOTONIC` nor `TIME_ACTIVE`.
- J.3.13(50) The tested `<time.h>` does not provide `TIME_THREAD_ACTIVE`.
- J.3.13(51) On Linux, glibc's `clock` reports combined user and system CPU time since process startup.
- J.3.13(52) The `TIME_UTC` epoch is January 1, 1970 at 00:00:00 UTC.
- J.3.13(53) In the `C` locale, `%Z` gives the standard or daylight saving time abbreviation for the specified time, or the empty string if it cannot be determined.
- J.3.13(54) If a restartable glibc conversion function receives a null state pointer, it uses an internal `mbstate_t` shared across threads.
- J.3.13(55) lrcc makes no claim of Annex F conformance.
  Each glibc function follows its own rounding rules. Correct rounding in the requested direction is not guaranteed for every transcendental function.

## J.3.14 Architecture

- J.3.14(1) The bundled [float.h](../include/float.h), [limits.h](../include/limits.h), and [stdint.h](../include/stdint.h) define the values and expressions.
  In a hosted environment, the last two headers include their system counterparts via `#include_next` when available.
  The table below summarizes widths and precision for the main types.
- J.3.14(2) During an object's lifetime, a pointer passed to another thread still refers to the original thread's automatic or thread-local object.
  Access must be synchronized to prevent data races.
  Direct references by name use TLSGD on ELF and TLVP on Darwin to obtain the address for the current thread.
- J.3.14(3) The least significant byte occupies the lowest address. Integers use two's complement, and real floating types use IEEE 754 binary single precision, double precision, or x87 extended precision.
  Complex values store the real part first, followed by the imaginary part.
  Padding contents are unspecified.
- J.3.14(4) Alignment requests greater than 16 bytes are rejected.
- J.3.14(5) Valid alignments are 1, 2, 4, 8, and 16 bytes. `alignas(0)` has no effect.
  A request that weakens a type's natural alignment is an error.
- J.3.14(6) `sizeof` and `alignof` return the byte counts in the table below.
  The size of an array is the element count times the element size. Its alignment is that of the element type.
  Structures and unions follow J.3.10(6).

| Type | Size in bytes | Alignment in bytes |
| --- | ---: | ---: |
| `bool`, `char` | 1 | 1 |
| `short` | 2 | 2 |
| `int`, `wchar_t`, `float` | 4 | 4 |
| `long`, `long long`, `double`, pointers | 8 | 8 |
| `long double`, `__int128` in GNU mode | 16 | 16 |
| `float _Complex` | 8 | 4 |
| `double _Complex` | 16 | 8 |
| `long double _Complex` | 32 | 16 |

Signed and unsigned variants of an integer type have the same size and alignment.
`size_t` is `unsigned long`.
For widths up to 64 bits, `_BitInt(N)` uses the smallest of 1, 2, 4, or 8 bytes that can hold the value, with alignment equal to its size.
For widths of 65 bits or more, the size rounds up to a multiple of 8 bytes and the alignment is 8 bytes.
Function arguments up to 128 bits use at most two integer registers. Values that do not fit in the available registers and values wider than 128 bits use memory.

## Conditional features and implementation limits

- `__STDC_VERSION__` is `201112L` for C11, `201710L` for C17, and `202311L` for C23.
  `__STDC_HOSTED__` is normally 1 and becomes 0 with `-ffreestanding`.
- lrcc defines `__STDC_NO_ATOMICS__` as 1 only with `-fno-atomics`.
  Normally, atomic operations on 1, 2, 4, or 8 bytes use x86-64 instructions. Other sizes use generic functions.
  Linux builds link with `-latomic`.
  lrcc strengthens explicit memory orders to `memory_order_seq_cst` and uses strong compare-and-exchange even for weak operations.
- lrcc supports automatic variable length arrays and complex numbers, so it leaves `__STDC_NO_VLA__` and `__STDC_NO_COMPLEX__` undefined.
  It also leaves `__STDC_NO_THREADS__` undefined and uses the target's `<threads.h>`.
  `__STDC_UTF_16__` and `__STDC_UTF_32__` are 1, subject to the limits on wide literal code generation in J.3.5(7).
- `#pragma STDC FENV_ROUND` is unsupported.
  The preprocessor does not pass the rounding direction or its scope to the IR, so lrcc cannot change constant conversion and SSE or x87 rounding for a selected region.
  `FENV_DEC_ROUND` has no effect because decimal floating types are unsupported.
  lrcc does not predefine `__STDC_IEC_60559_BFP__`, `__STDC_IEC_60559_DFP__`, or `__STDC_IEC_60559_COMPLEX__`.
- C23 `#embed` normally reads 8-bit elements.
  The `lrcc::width(16)` extension combines pairs of bytes in little-endian order and diagnoses an unpaired final byte.
  `limit` counts elements of the selected width.
  `__STDC_EMBED_NOT_FOUND__`, `__STDC_EMBED_FOUND__`, and `__STDC_EMBED_EMPTY__` are 0, 1, and 2, respectively.
