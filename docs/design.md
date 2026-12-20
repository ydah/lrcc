# lrcc design — A C compiler targeting C23 conformance with a Lrama-generated parser

- Document version 0.1 (first edition)
- Written on December 20, 2026
- This document is for developers implementing lrcc. It assumes familiarity with C and the basic stages of a compiler (lexical analysis, parsing, semantic analysis, and code generation).
- The implementation guide (`procedure.md`) describes the order of implementation and the completion criteria for each stage.
- lrcc is a working name.

## 1. Summary

lrcc is a C compiler that aims to conform to C23 (ISO/IEC 9899:2024). Lrama generates the parser, and we write the rest of the compiler in C. Lrama is an LALR(1) parser generator written in Ruby. It produces a C parser from a grammar file whose syntax closely resembles Bison’s. Only the build requires Ruby. The resulting compiler runs without it.

Six decisions shape the design.

1. Target x86-64 Linux first (System V ABI, ELF). Use glibc or musl for the standard library and supply compiler-specific headers such as stddef.h and tgmath.h.
2. Write the compiler in C17 without GNU extensions and reach self-hosting (compiling lrcc with itself) during development.
3. Build typedef name recognition into the grammar using the method of Jourdan and Pottier (J&P). The lexical filter returns two tokens per identifier, NAME followed by TYPE or VARIABLE. It chooses the second token when the parser requests it. Keep the grammar conflict-free with `%expect 0`.
4. Run semantic analysis as a separate step after parsing each external declaration.
5. Use an intermediate representation in SSA form and implement x86-64 instruction selection and register allocation in lrcc. Delegate assembly and linking to the system’s as and ld.
6. Track conformance in a table that maps each paragraph under “Constraints” in the standard to diagnostics and tests. Also check conformance through differential testing against GCC and Clang and through self-hosting.

We tested the third decision (how to recognize typedef names) by prototyping a grammar that includes C23 syntax with Lrama 0.8.0 (Section 8.6). The LALR(1) grammar had 774 states and no conflicts. The prototype parsed all 50 .c files from Lua and zlib, roughly 170,000 lines after preprocessing.

## 2. Goals and scope

### 2.1 Conformance target

The target is C23, officially ISO/IEC 9899:2024, published in October 2024. The value of `__STDC_VERSION__` is 202311L. Since the published standard costs money, we use the publicly available draft N3220 for development. N3220 is the first working draft of the next revision (C2y) and differs from C23 only in editorial corrections.

lrcc aims to conform as a hosted implementation. libc provides most of the standard library required by the standard. The table shows how lrcc and libc divide the work.

| Area | Provider | Details |
|---|---|---|
| Language (Clause 6 of the standard) and preprocessing | lrcc | Implement all required features |
| Freestanding headers | Bundled with lrcc | Section 2.3 |
| Headers that depend on compiler features, such as tgmath.h, stdatomic.h, and stdckdint.h | Bundled with lrcc | Section 13 |
| Rest of the standard library | libc | Availability of functions added in C23 depends on the libc version |

### 2.2 Conditional features

C23 lets implementations choose which conditional features to support. The table describes the plan for lrcc. Even for features we plan to support, we will finalize the feature test macros only after implementation and testing.

| Feature | Feature test macro | Plan |
|---|---|---|
| Variable length arrays (VLAs) with automatic storage duration | `__STDC_NO_VLA__` | Support them and leave the macro undefined |
| Complex types | `__STDC_NO_COMPLEX__` | Support them |
| Atomic types | `__STDC_NO_ATOMICS__` | Support them. Call libatomic for types whose size prevents lock-free operations |
| Threads (threads.h) | `__STDC_NO_THREADS__` | Rely on libc. glibc 2.39 provides threads.h |
| Binary floating point (Annex F) | `__STDC_IEC_60559_BFP__` | Support it |
| Complex arithmetic (Annex G) | `__STDC_IEC_60559_COMPLEX__` | Follow Annex G for complex multiplication and division. Omit imaginary types (`_Imaginary`). Check the Annex G requirements before deciding whether we can define the macro [To confirm] |
| Decimal floating point | `__STDC_IEC_60559_DFP__` | Add support in a later phase. Until then, leave the macro undefined and diagnose declarations using `_Decimal32` and similar types as unsupported |
| Interchange and extended floating-point formats (e.g., `_Float32` in Annex H) | `__STDC_IEC_60559_TYPES__` | Defer support for now (Section 14.3) |
| Bounds-checking interfaces (Annex K) | `__STDC_LIB_EXT1__` | Leave these to libc |

### 2.3 Freestanding environments

With `-ffreestanding`, assume only the facilities listed in Clause 4, paragraph 7 of the standard. C23 includes the following facilities.

- The headers float.h, iso646.h, limits.h, stdalign.h, stdarg.h, stdbit.h, stdbool.h, stddef.h, stdint.h, and stdnoreturn.h
- Most of string.h (excluding strcoll, strdup, strerror, strndup, strtok, and strxfrm)
- memalignment from stdlib.h

The lrcc runtime (rt/) provides the freestanding string.h functions.

### 2.4 Target environment

| Item | Details |
|---|---|
| Target | x86-64 Linux with the System V AMD64 psABI and the ELF object format |
| libc | Use glibc 2.39 (Ubuntu 24.04) as the baseline and support musl as well |
| Host | Same as the target. Defer cross-compilation for now, but keep target-specific information in TargetInfo |
| Output | Assembly in AT&T syntax for GNU as. Use as and ld from binutils |

### 2.5 Out of scope

The project excludes C++ and Objective-C, Windows output (PE/COFF and the Microsoft ABI), a custom assembler and linker, and full compatibility with GNU C extensions. We will adopt only the extensions needed under the policy in Section 14. Once the C2y standard stabilizes, we will make its features available under `-std=c2y` (Section 20).

## 3. Architecture

### 3.1 Compilation pipeline

```
Source (.c)
  │
  ├─[Preprocessor] Translation phases 1–4
  │     Preprocessing token stream
  ├─[Lexical filter] ◄── Is this identifier a type name? ── [Name context]
  │     Token stream                                               ▲
  ├─[Lrama-generated parser] ── Declare names, enter/exit scopes ──┘
  │     AST for one external declaration
  ├─[Semantic analysis]
  │     Typed AST
  ├─[IR generation] → [Optimization (-O1)] → [ABI lowering]
  │     IR in SSA form
  ├─[Instruction selection] → [Register allocation] → [Assembly emission]
  │     .s
  └─ as → .o → ld → Executable
```

### 3.2 Components

| Component | Location | Responsibilities |
|---|---|---|
| Driver | src/driver | Parse options, invoke each stage, and run as and ld |
| Support library | src/support | Arenas, string interning, dynamic arrays and hash tables, source locations, diagnostics (Section 5) |
| Preprocessor | src/pp | Translation phases 1–4, including macro expansion, #include, and #embed (Section 6) |
| Lexical filter | src/parse/lexer.c | Convert preprocessing tokens to parser tokens (Section 7) |
| Parser | src/parse/c23.y | Grammar, AST construction, and name context operations (Section 8) |
| Name context | src/parse/namectx.c | Track scopes solely to determine whether an identifier is a typedef name (Section 8.3) |
| Semantic analysis | src/sema | Check types, declarations, expressions, statements, and initializers. Evaluate constant expressions and lay out structures (Section 9) |
| IR | src/ir | IR in SSA form, IR generation, verifier, and text output (Section 10) |
| Optimization | src/opt | mem2reg, constant propagation, unreachable code elimination, and other passes (Section 11) |
| x86-64 | src/target/x86_64 | ABI, instruction selection, register allocation, stack frames, and assembly emission (Section 12) |
| Bundled headers | include/ | stddef.h, stdarg.h, tgmath.h, and others (Section 13) |
| Runtime | rt/ | Helper functions for _BitInt operations, complex multiplication and division, and more (Section 13) |
| Tools | tools/ (Ruby) | Generate tables, run tests, generate ABI tests, and summarize conformance (Section 4.4) |

### 3.3 Mapping to translation phases

The table maps the standard’s translation phases (5.1.1.2 in C17) to compiler components.

| Phase | Work | Component |
|---|---|---|
| 1–3 | Read characters, splice lines (`\` followed by a newline), and split the input into preprocessing tokens and whitespace | Preprocessor lexer |
| 4 | Execute preprocessing directives, expand macros, and handle `_Pragma` | Preprocessor |
| 5 | Convert escapes in character constants and string literals to values in the execution character set | Lexical filter |
| 6 | Concatenate adjacent string literals | Lexical filter |
| 7 | Convert to tokens, parse, perform semantic analysis, and translate | Lexical filter, parser, semantic analysis, IR and subsequent stages |
| 8 | Link | System ld |

### 3.4 Processing one external declaration at a time

The parser invokes semantic analysis each time it reduces an external declaration (a function definition or a declaration). For a function definition, it proceeds through IR generation and code generation, then discards the function’s AST and IR. This avoids keeping the entire translation unit’s AST in memory. Even for a large translation unit such as the SQLite amalgamation, the compiler needs only enough memory for one large function. It can also report errors in source order.

The compiler defers decisions that require the entire translation unit until the end. These include finalizing tentative definitions and deciding whether to emit external definitions for inline functions. To support the latter, the compiler buffers assembly for each function and decides whether to emit it and what linkage to give its symbol at the end of the translation unit.

## 4. Lrama as a build-time dependency

### 4.1 Build conventions

The prototype used the Lrama 0.8.0 release. The compiler pins a Git revision from Lrama’s master branch in Gemfile.lock for string aliases and separate parser entry points. The Lrama gem requires Ruby 2.5 or newer, but the documentation assumes Ruby 3.1 or newer, so use Ruby 3.1 or newer for development. We built the prototype with Ruby 3.3.6.

Follow these conventions when building the parser.

- Generate parser.c, parser.h, and parser.output for C and expr.c and expr.output for preprocessing expressions in build/gen/. Keep generated files out of the repository. Include them in release tarballs so users can build without Ruby.
- The generated parser.c uses the exact path passed to `--header` in its `#include`. Run Lrama from the repository root and compile parser.c with `-I.`. In the prototype, gcc 13 with `-std=c17 -pedantic -Wall -Wextra` issued a single warning about an unused parameter. Apply `-Wno-unused-parameter` only to parser.c.
- Put `%expect 0` in the grammar file and always pass `-W` to Lrama. With `-W`, Lrama warns about empty rules that lack `%empty`, so mark every empty rule with `%empty`.
- Put `.DELETE_ON_ERROR:` in the Makefile. Lrama writes its output files even when it finds conflicts and exits with status 1. Without this directive, a broken parser.c would remain for the next make invocation to use.
- If the grammar file contains Japanese comments, run Lrama with `LANG=C.UTF-8`. With a US-ASCII locale, Lrama stops with “invalid byte sequence in US-ASCII”.

### 4.2 Behavior verified in Lrama 0.8.0

We checked the Lrama behavior this design relies on against the 0.8.0 source and the prototype.

| Topic | Observed behavior | Design decision |
|---|---|---|
| Parser interface | Lrama always generates a pure (reentrant) parser (README). It uses the conventional interface where yyparse calls yylex and has no push API. `%parse-param` and `%lex-param` add parameters | Keep all state in the Parser struct and avoid global variables |
| Locations | With `%locations`, yylex receives a location argument. Override the location type with `#define YYLTYPE` and define `YYLLOC_DEFAULT` as well | Use an 8-byte range type (Section 5.3) |
| Parameterized rules | Define them with `%rule`. Tags can appear at the call site (`option(X) <tag>`) or in the definition (`%rule f(X) <tag>: ...`). Lrama also supports `%inline` and the standard library’s `ioption` | Write the J&P list rules with `%rule` (Section 8.4) |
| String aliases in rules | Lrama accepts `%token PTR "->"` but stops with an internal error (undefined method 'first_line' for nil) if a rule uses `"->"` | Use token names in rules. Aliases appear only in syntax error messages |
| `%code` | Lrama accepts `%code requires` and `%code provides`. Unqualified `%code { }` causes a syntax error, as does placing `%{ %}` anywhere except the start of the declarations section | Put implementation #include directives in the opening `%{ %}` |
| Conflict checks | With `%expect N`, Lrama exits with status 1 if the shift/reduce conflict count differs from N or if there are any reduce/reduce conflicts. Without `%expect`, it exits with status 0 even on conflicts and warns only with `-W` | Always use `%expect 0` and `-W` |
| Investigating conflicts | The `-r states,solved` report lists conflicting tokens and the states where their lookaheads originated. `-r counterexamples` triggered an internal error (NoMethodError) on the prototype grammar | Investigate conflicts with the states report |
| `api.prefix` | Neither the generator nor the templates handle `api.prefix` | The pinned Git revision supports a second parser with its own prefix (Section 6.1) |
| IELR(1) | `%define lr.type ielr` enables experimental support. The prototype grammar produced the same 774 states as LALR(1) | Use LALR(1). Reserve IELR(1) for conflicts specific to LALR |
| Error repair | With `-e`, Lrama uses part of the method of Corchuelo et al. to insert tokens and continue parsing. `%error-token` supplies values for inserted tokens | Section 8.7 |
| Syntax diagrams | `--diagram` generates HTML syntax diagrams. It requires the railroad_diagrams gem | Use diagrams to document the grammar |

### 4.3 Licensing

Lrama uses the MIT license, but the parser skeleton (three files in template/bison) uses GPL 3 or later. The generated parser.c includes the same special exception as Bison. It allows distribution of programs containing the generated parser under any terms, provided the program itself is not a parser generator. Review the wording of the exception directly before deciding how to license lrcc.

The grammar follows the structure of Jourdan and Pottier’s C11parser (Inria, BSD 3-Clause license). Retain the original copyright notice and license text wherever we port rules with little or no change.

### 4.4 Tools written in Ruby

Since the build already requires Ruby, we also use it for auxiliary tools. None of these tools play a role at compiler runtime.

| Tool | Purpose |
|---|---|
| tools/gen_unicode.rb | Generate tables of valid identifier characters (C arrays) from Unicode XID_Start and XID_Continue |
| tools/run_tests.rb | Run tests and compare the results with expectations (Section 17) |
| tools/gen_abi_tests.rb | Generate ABI tests for combinations of argument and return types (Section 17.2) |
| tools/conformance.rb | Read the conformance tables (spec/) and tally unsupported constraints and features (Section 17.3) |

## 5. Support library

### 5.1 Memory

Allocate memory from arenas without freeing individual objects. There are two kinds of arenas. The translation unit arena holds types, declarations, and interned strings until the end of the translation unit. The function arena holds the function body’s AST, IR, and machine instructions. Clear it after emitting the function’s assembly.

### 5.2 Strings

Intern identifiers so a pointer comparison suffices to check whether two spellings match. Use the interned pointers for keyword recognition and name context lookups as well.

### 5.3 Source locations

A source location (SrcLoc) is a sequential 32-bit number. Assign a range of numbers to the contents of each file and to the output of each macro expansion, following the approach of Clang’s SourceLocation. A binary search of the range table maps a number to a filename, line, and column. For tokens produced by macro expansion, record both the expansion site and the spelling location (inside the macro definition) so diagnostics can say “in expansion of macro X”.

The location type passed to Lrama (YYLTYPE) is an 8-byte pair of SrcLoc values for the start and end. Lrama’s default location type uses four ints for lines and columns. Override it in `%code requires` as shown below. We verified that the prototype generated and compiled successfully with this definition.

```c
#include <stdint.h>
typedef uint32_t SrcLoc;
typedef struct SrcRange { SrcLoc begin, end; } SrcRange;
#define YYLTYPE SrcRange
#define YYLTYPE_IS_DECLARED 1
#define YYLLOC_DEFAULT(Cur, Rhs, N)                                  \
    do {                                                             \
        if (N) { (Cur).begin = YYRHSLOC(Rhs, 1).begin;               \
                 (Cur).end   = YYRHSLOC(Rhs, N).end; }               \
        else   { (Cur).begin = (Cur).end = YYRHSLOC(Rhs, 0).end; }   \
    } while (0)
```

Leave `YYLTYPE_IS_TRIVIAL` undefined. Defining it triggers a warning for the skeleton’s default location initializer `{1, 1, 1, 1}`. In builds with YYDEBUG enabled, the display function also fails to compile because it uses fields such as first_line. We confirmed both issues in the prototype.

### 5.4 Diagnostics

Identify diagnostics by ID. List them in an X-macro file (diag.def) with one line per diagnostic giving its ID, severity, message, and the corresponding part of the standard. Use GCC’s “file:line:column: error: message” format, followed by the source line and a caret (^). Section 16 describes the `-verify` mode used in tests.

## 6. Preprocessor

### 6.1 Structure

The handwritten preprocessor has two layers. The lower layer extracts preprocessing tokens from the input after line splicing. The upper layer executes preprocessing directives and expands macros. The lexical filter consumes the resulting stream of preprocessing tokens one at a time. With `-E`, the preprocessor converts this stream back to text for output.

Each preprocessing token stores its kind, interned spelling, location, whether whitespace precedes it, and whether it starts a line. It also carries a hide set for macro expansion (Section 6.2).

Lrama generates a second parser from `src/pp/expr.y` for `#if`, `#elif`, and `#embed` arguments. The directive `%define api.prefix {pp_}` gives it the entry point `pp_parse`. Named terminals let it use `api.token.raw`. Inlining the binary operators exposes their precedence to Lrama. Typed midrule actions save and restore the evaluation flag for `&&`, `||`, and `?:`. The parser checks the syntax of both branches and uses both types for `?:`, even when it suppresses arithmetic diagnostics in a skipped branch.

The preprocessor expands macros before invoking the expression parser. It computes values using intmax_t and uintmax_t and handles `defined`, `__has_include`, `__has_embed`, `__has_c_attribute`, and `__has_builtin`. C23 makes `true` and `false` keywords and treats them as 1 and 0 respectively in `#if`. We confirmed that GCC 13 with `-std=c2x` also evaluates `#if true` as true and `#if false` as false. Replace all other identifiers with 0.

### 6.2 Macro expansion

Expand macros using Prosser’s algorithm. Each token carries a set of the names of macros that produced it (a hide set). Macros in this set cannot expand again for that token. The small C compiler chibicc uses this approach as well.

Fully expand arguments to function-like macros before substitution except when they serve as operands of `#` or `##`. If `##` fails to produce a valid preprocessing token, the standard leaves the behavior undefined, but lrcc reports an error. C23’s `__VA_OPT__(...)` emits its contents only when the variadic arguments are nonempty. Its contents can also use `#` and `##`.

Turn every example labeled EXAMPLE in the preprocessing section of the standard into a test.

### 6.3 Preprocessing features added in C23

| Feature | Implementation notes |
|---|---|
| `#elifdef`, `#elifndef` | Use the semantics of `#elif defined X` and its negation, respectively. Recognize both directives even in skipped groups |
| `#warning` | Issue a warning in the same format as `#error` and continue processing |
| `#embed` | Section 6.4 |
| `__has_include`, `__has_embed`, `__has_c_attribute` | Evaluate only in `#if` expressions. Treat them as defined macros for `#ifdef` and `defined` |
| `__VA_OPT__` | Section 6.2 |
| `true` and `false` in `#if` | Section 6.1 |
| Digit separators in pp-numbers | Read `1'000'000` as a single pp-number. Include `'` only when a digit or letter immediately follows it |
| `::` | Read as one punctuator. Used for attribute namespaces (`gnu::aligned`) |
| Removal of trigraphs | Ignore trigraphs in C23. In `-std=c17` or earlier modes, process them only with `-trigraphs` |

The return value of `__has_c_attribute` needs care. Following a WG14 decision, GCC changed to return 202311L for all standard attributes. cppreference and Clang give values based on when each attribute was adopted (201904L for `deprecated`). Check the table in N3220 before implementation [To confirm].

### 6.4 #embed

`#embed` replaces file contents with a comma-separated list of integer constants, one per byte. Support the parameters `limit`, `prefix`, `suffix`, and `if_empty`. For all other parameters, including vendor extensions, report an error in `#embed` and return `__STDC_EMBED_NOT_FOUND__` in `__has_embed`. The values of `__STDC_EMBED_NOT_FOUND__`, `__STDC_EMBED_FOUND__`, and `__STDC_EMBED_EMPTY__` are 0, 1, and 2 respectively.

The preprocessor emits the file contents as a single EMBED token containing a pointer to the data and its length. The lexical filter expands it into integer constants and commas as it passes tokens to the parser. This preserves the semantics required by the standard without allocating a preprocessing token for each byte.

A later phase will improve performance when embedding several MB of data in an initializer. One option is to add a grammar rule that accepts EMBED as a single token only where an initializer list element can appear. Only the parser state can identify that position, so we need to test whether Lrama’s `%after-shift` and `%after-reduce` hooks can track it [To verify].

### 6.5 Predefined macros

| Category | Macros |
|---|---|
| Defined by the standard | `__STDC__` (1), `__STDC_VERSION__` (202311L), `__STDC_HOSTED__` (0 with `-ffreestanding`), `__STDC_UTF_16__`, `__STDC_UTF_32__`, `__STDC_EMBED_*`, `__FILE__`, `__LINE__`, `__DATE__`, `__TIME__`, feature test macros for conditional features (Section 2.2), `__STDC_ISO_10646__` |
| Target | `__x86_64__`, `__x86_64`, `__amd64__`, `__amd64`, `__linux__`, `__linux`, `__gnu_linux__`, `__unix__`, `__unix`, `__ELF__`, `__LP64__`, `_LP64`, `__CHAR_BIT__`, `__SIZEOF_INT__` and other `__SIZEOF_*__` macros, `__BYTE_ORDER__`, `__ORDER_LITTLE_ENDIAN__`, and type name macros such as `__SIZE_TYPE__` |
| lrcc | `__lrcc__` (version number) |

Select the target macro values by comparing them with the output of `gcc-14 -dM -E -x c /dev/null`. Leave `__GNUC__` and related macros undefined by default (Section 14).

For compilers other than GCC, glibc’s stdc-predef.h unconditionally defines `__STDC_IEC_559__`, `__STDC_IEC_60559_BFP__` (201404L), `__STDC_IEC_559_COMPLEX__`, `__STDC_IEC_60559_COMPLEX__` (201404L), and `__STDC_ISO_10646__` (201706L). We checked the file in glibc 2.39 on Ubuntu 24.04. GCC includes this file implicitly. lrcc skips it and defines equivalent macros itself, with values reflecting the requirements lrcc actually meets (Section 2.2). Since `__STDC_ISO_10646__` describes a property of libc, read its value from stdc-predef.h at build time.

### 6.6 Include search order

For `#include "..."`, search in the order below. For `#include <...>`, start at step 3 (`-I`).

1. The directory containing the including file
2. Directories specified with `-iquote`
3. Directories specified with `-I`
4. Directories specified with `-isystem`
5. The headers bundled with lrcc (include/)
6. System directories (/usr/local/include, /usr/include/x86_64-linux-gnu, /usr/include)
7. Directories specified with `-idirafter`

Searching bundled headers before the libc directories ensures that lrcc supplies headers such as stddef.h. Implement the GNU extension `#include_next` so a bundled header can include the libc header of the same name, as when the bundled limits.h includes libc’s limits.h.

Support the widely used nonstandard `#pragma once` and recognize include guards to avoid reopening guarded files after the first read. Limit include depth to 200 to diagnose infinite recursion.

### 6.7 #pragma

Handle the `#pragma STDC` directives FP_CONTRACT, FENV_ACCESS, CX_LIMITED_RANGE, FENV_ROUND, and FENV_DEC_ROUND. Default FP_CONTRACT to OFF so floating-point multiplication and addition stay separate instructions. Where FENV_ACCESS is ON, avoid constant folding, moving, or eliminating floating-point operations. For FENV_ROUND, generate code that switches the rounding mode before and after operations in its scope (planned for a later phase). Ignore unknown `#pragma` directives and warn about them with `-Wunknown-pragmas`. For `_Pragma("...")`, convert the string back into preprocessing tokens and process them as a `#pragma` directive.

## 7. Lexical filter

The lexical filter sits between the preprocessing token stream and the parser. It implements yylex, which the Lrama parser calls. It buffers a few tokens of lookahead and performs the conversions below. Many of these conversions resolve distinctions that the grammar cannot make with a single lookahead token.

| Input | Output | Rationale |
|---|---|---|
| Identifier other than a keyword | Return NAME, then TYPE or VARIABLE on the next call | Recognize typedef names (Section 8.2). Choose the second token using the name context at the time of the request |
| Keyword spelling | Keyword token | Depends on `-std`. In C17 and earlier, `bool`, `true`, `typeof`, and others are identifiers. Map older spellings such as `_Bool` and `_Thread_local` to the same tokens as their newer equivalents |
| `[` immediately followed by `[` | ATTR_OPEN | Opens an attribute. In C23, two consecutive `[` tokens can occur only at the start of an attribute or inside its arguments. This avoids conflicts with array declarators |
| `_Atomic` immediately followed by `(` | ATOMIC_TS | The standard requires interpreting `_Atomic` immediately followed by `(` as a type specifier. Distinguish it from the type qualifier `_Atomic` |
| `:` immediately after `enum`, optional attributes, and an identifier, followed by the start of a type | ENUM_COLON | Distinguish an enum’s underlying type (C23) from a bit-field width (Section 8.5) |
| pp-number | Integer or floating-point constant | Determine the type from the suffix and base and compute the value (see below) |
| Character constant or string literal | Constant or string | Convert escapes to values and concatenate adjacent strings (translation phases 5 and 6) |
| EMBED | Sequence of integer constants and commas | Section 6.4 |

For numeric constants, support C23 binary notation (`0b`), digit separators (`'`), `_BitInt` suffixes (`wb`, `uwb`), and decimal floating-point suffixes (`df`, `dd`, `dl`). Determine an integer constant’s type from the standard’s table based on its suffix and whether it is decimal. Store the value as an arbitrary-precision integer (Section 9.5). Convert floating-point constants with the host’s strtof, strtod, and strtold. The glibc versions of these functions round correctly, so they suffice as long as the host and target match. Implement our own conversions when adding cross-compilation support.

When concatenating string literals, check prefix combinations (`u8`, `u`, `U`, `L`) against the standard’s rules. C23 introduces `u8` character constants, which have type unsigned char (char8_t).

## 8. Parsing with typedef name recognition in the grammar

### 8.1 Approach

Write the grammar in a single Lrama grammar file (src/parse/c23.y). Use LALR(1) with `%expect 0` to keep both shift/reduce and reduce/reduce conflicts at zero. Use `%nonassoc` to assign precedence only for the dangling else. Lrama excludes conflicts resolved by precedence from its count.

Base the syntax rules on the standard’s grammar and adapt them using the J&P method. The standard’s treatment of typedef names prevents an LR(1) parser from using its grammar directly.

Limit semantic actions to calling AST node constructors and manipulating the name context. Leave type computation and checking to semantic analysis.

The grammar can accept slightly more than the standard permits. If semantic analysis diagnoses the extra cases as constraint violations, the compiler still issues the required diagnostics. This also helps users by explaining the specific cause of an error.

### 8.2 Distinguishing type names from other identifiers

Parsing C requires knowing whether an identifier is a typedef name. In `T * x;`, a typedef name T makes this a declaration of x, while a variable T makes it an expression statement that multiplies T by x. A common solution, known as the lexer hack, has the lexer consult the symbol table and return a distinct token (TYPEDEF_NAME) for typedef names.

With an LR parser, this approach can classify a name too early. To decide whether to reduce, an LR parser reads the next token in advance. If that lookahead is an identifier, the lexer may decide whether it names a type before the scope changes. In the example below, the parser may read the first `T` in the body before the reduction that brings the parameters into scope there.

```c
typedef int T;
int f(int T) { T = 1; return T; }   /* T in the body is the parameter (a variable). */
```

The J&P method solves this by splitting each identifier into two tokens. The lexical filter first returns NAME, which carries the spelling. When the parser requests the next token, the filter uses the current name context to return TYPE or VARIABLE. The parser requests the classification token after shifting NAME. By then, all reductions triggered by NAME as lookahead, including scope updates, have finished. The grammar uses these tokens as shown below.

```yacc
typedef_name: NAME TYPE     { $$ = $1; } ;
var_name:     NAME VARIABLE { $$ = $1; } ;
general_identifier          /* Declarators, labels, member names, tags, etc. */
    : typedef_name { $$ = $1; }
    | var_name     { $$ = $1; }
    ;
```

This method has the added benefit that checking the grammar also checks the timing of classification. If any part of the grammar needed to distinguish type names before shifting NAME, both rules would have the same lookahead, NAME, and Lrama would report a conflict. Successful generation with `%expect 0` therefore rules out premature classification.

### 8.3 Name context

The name context tracks scopes for a single purpose, determining whether an identifier is a typedef name. It is separate from the symbol table used in semantic analysis because semantic analysis has yet to process the declaration when the parser needs this information.

A hash table maps each identifier to a stack of bindings. A separate stack tracks scopes. Each scope holds a list of the identifiers bound there and a log of bindings (identifier and kind pairs in declaration order). The name context supports six operations.

| Operation | Effect | When called |
|---|---|---|
| push | Push a new scope | On reduction of save_context (an empty rule) |
| pop | Remove all bindings created in the innermost scope | At the end of a compound statement, selection statement, iteration statement, parameter list, or parenthesized declarator |
| declare(identifier, kind) | Bind the identifier as a typedef name or variable in the innermost scope | On reduction of a declarator or enumerator |
| is_typedef(identifier) | Return whether the innermost binding is a typedef name | From the lexical filter |
| capture | Copy the binding log of the innermost scope | At the end of a parameter list |
| replay(log) | Register the recorded bindings again in the current scope | On entry to a function body |

Register bindings according to the standard’s scope rules. The scope of an ordinary identifier starts immediately after its declarator is complete. For example, in `int T = 1, y = T * 2;`, the T in `T * 2` denotes the variable just declared. Register the binding when reducing the declarator (with `=` or `,` as lookahead). An enumeration constant’s scope starts immediately after its enumerator, so register it when reducing the entire enumerator, including any `= constant-expression`.

The grammar determines whether to register a typedef name or a variable. The J&P method uses separate nonterminals for declaration specifier sequences containing exactly one `typedef` (declaration_specifiers_typedef) and those containing none. Declarators following the former reduce to declarator_typedefname and those following the latter to declarator_varname. Each rule registers the binding in its semantic action, so the actions need no state of their own.

A function definition must bring its parameters into scope in the body. Parse the parameter list in a scope pushed by save_context. At the end of the list, use capture to save the binding log in the declarator’s semantic value. Pop the scope immediately because parameter scope ends there for declarations that do not define a function. Once the parser recognizes a function definition (with the body’s opening `{` as lookahead), push a fresh scope, replay the log, and register the function name as a variable. Pop the scope at the end of the body.

The declarator’s kind determines whether it carries parameters for a function definition. There are three kinds, “identifier”, “function”, and “other”. Only a function declarator applied directly to an identifier has kind “function”. In `int (*f)(int T)`, f is a pointer to a function and therefore has kind “other”.

Here lrcc differs from the J&P reference implementation (C11parser) in one respect. The reference implementation changes a declarator’s kind to “other” even when parentheses merely enclose it, so the parameter T is invisible in the body of `int (f)(int T) { ... }`. Parenthesizing a function name is valid and useful, for instance, when defining a function with the same name as a function-like macro. In lrcc, parentheses alone leave the declarator’s kind unchanged. In the prototype, the reference implementation’s approach caused a syntax error on the following code. Preserving the kind allowed it to parse.

```c
typedef int T;
int (f)(int T) { T = 1; return T; }
```

### 8.4 Writing conflict-free rules

#### Distinguish declaration specifier sequences by the number of type specifiers

The standard’s grammar allows declaration specifiers to repeat in any order. As written, it leaves open whether T in `unsigned T;` is a type specifier or a declarator. The J&P method splits type specifiers into those that can combine with others (such as `int`, `unsigned`, `long`, `_Complex`, and `_BitInt(N)`) and those that must stand alone (such as `void`, `bool`, structures, enumerated types, typedef names, and `typeof`). It then defines two kinds of sequences. One contains exactly one standalone type specifier. The other contains one or more combinable type specifiers. This ensures that an identifier after `int` is always a declarator. Before any type specifier, an identifier is a type specifier except in declarations with type inference (Section 8.5).

Define these two list rules in Lrama with `%rule`. Lrama’s standard library defines `list(X)` using left recursion. A left-recursive list requires an empty reduction at the start of the sequence, which causes conflicts here. Using `list` produced 61 shift/reduce conflicts in the prototype. Define a right-recursive list for this purpose.

```yacc
%rule rlist(X): %empty
              | X rlist(X)
              ;
%rule list_eq1(A, B): A rlist(B)          /* Exactly one A */
                    | B list_eq1(A, B)
                    ;
%rule list_ge1(A, B): A rlist(B)          /* At least one A */
                    | A list_ge1(A, B)
                    | B list_ge1(A, B)
                    ;

declaration_specifiers
    : list_eq1(type_specifier_unique, declaration_specifier) opt_attrs
    | list_ge1(type_specifier_nonunique, declaration_specifier) opt_attrs
    ;
```

#### Avoid empty rules before NAME

If one alternative has an optional part (a nullable nonterminal) before NAME and another omits it, the parser must decide whether to perform an empty reduction with NAME as lookahead. This creates a conflict. For example, writing a label as `opt_attrs general_identifier ':'` conflicts with an identifier at the start of an expression statement. Separate alternatives for labels with and without attributes avoid the conflict. To avoid multiplying alternatives, use Lrama’s `ioption`, which expands optional parts inline. The prototype uses it to distinguish `[*]` from `[*p]` in abstract array declarators.

#### Resolve ambiguous parameter declarations with a dedicated declarator

When a parenthesized identifier in a parameter declaration could be either a typedef name or a parameter name, the standard requires parsing it as a typedef name (C17 6.7.6.3, paragraph 11). In `typedef int T; int f(int (T));`, `(T)` is an abstract declarator for a function taking one parameter of type T. The J&P grammar deliberately leaves a reduce/reduce conflict here and resolves it by rule order. Running that grammar through Lrama confirms a reduce/reduce conflict in this one state. Lrama’s `%expect` permits no reduce/reduce conflicts, so we cannot use that approach.

lrcc uses a declarator specific to parameter declarations. Inside parentheses, the leading name must be a variable name (NAME VARIABLE). If a typedef name immediately follows the opening parenthesis, the abstract declarator is the only possible interpretation. Rewriting the J&P grammar this way eliminated all Lrama conflicts (see Appendix A for the rules).

#### Start both rules with the same empty rule

The J&P grammar also includes save_context in the parenthesized declarator `'(' save_context declarator ')'`. This serves no scoping purpose. Immediately after the opening parenthesis, the parser cannot yet tell whether a parameter list (`scoped(parameter_type_list)`, which starts with save_context) or a declarator follows. Starting both rules with the same empty rule defers the decision. Since save_context pushes a scope in lrcc, the semantic action for the parenthesized declarator pops it.

#### Dangling else

```yacc
%nonassoc below_ELSE
%nonassoc ELSE
selection_statement
    : IF '(' expression ')' scoped(statement) ELSE scoped(statement)
    | IF '(' expression ')' scoped(statement) %prec below_ELSE
    | SWITCH '(' expression ')' scoped(statement)
    ;
```

### 8.5 Syntax added in C23

We included all of the following rules in the prototype grammar and confirmed that they introduced no conflicts.

| Syntax | Handling |
|---|---|
| Attributes `[[...]]` | The lexical filter converts `[[` to ATTR_OPEN. Use `attribute_specifier: ATTR_OPEN attribute_list ']' ']'`. Allow attributes at the start of a declaration, at the end of a declaration specifier sequence, after a declarator’s identifier, after array and function declarators, after `*`, and after `struct`, `union`, or `enum`. Also allow them on enumerators, member declarations, parameter declarations, statements, and labels, and in attribute declarations (`[[fallthrough]];`). Read arguments as balanced token sequences. Attribute names may be keywords (`[[_Noreturn]]`, `[[gnu::const]]`) |
| Type inference with `auto` | Use a separate rule (inferred_declaration) for a declaration specifier sequence with no type specifiers followed by a variable name declarator. Restrict the declarator to var_name. C23 6.7.9, paragraph 3 prohibits type inference when redeclaring a typedef name in an inner block. Violating this rule results in undefined behavior, so the parser can reject `auto T = 1;` as a syntax error when T is a typedef name. The token after NAME (TYPE or VARIABLE) determines which rule applies, avoiding conflicts. Semantic analysis checks that `auto` is present |
| Underlying enum type `enum E : T { ... }` | To distinguish this from a bit-field such as `enum E : 3;`, the lexical filter looks at the token after `enum identifier :` and converts `:` to ENUM_COLON if the token begins a type. Give the bodyless form `enum E : T;` its own declaration rule because the standard permits it only as a standalone declaration. Exclude structure, union, and enum specifiers and attributes from the underlying type sequence. Otherwise, a subsequent `{` or attribute could belong to either construct |
| Labels before declarations or at the end of a block | Give block_item three alternatives, a declaration, an unlabeled statement, or a label. This matches the C23 grammar |
| `typeof`, `typeof_unqual` | Parse the contents of the parentheses as an expression or a type name. TYPE or VARIABLE after NAME determines which |
| `_BitInt(N)` | Treat it as a combinable type specifier to allow `unsigned _BitInt(N)` |
| Single-argument `static_assert` | Provide two rules |
| Empty initializer `{}` | Add `'{' '}'` to braced_initializer |
| Compound literals with a storage class, such as `(static int){1}` | Add `'(' storage-class-specifiers type-name ')'` as a separate alternative |
| `constexpr`, `thread_local`, `alignas`, `bool`, `true`, `false`, `nullptr` | Treat these as keywords |
| Unnamed parameters in function definitions | The grammar already accepts them. Allow them in function definitions during semantic analysis |
| Removal of K&R-style function definitions and treatment of `()` | Omit the identifier list rule. Treat `()` as an empty parameter type list |
| Functions with only `...` as their parameter list | Add an alternative consisting solely of ELLIPSIS to parameter_type_list |

### 8.6 Prototype results

We tested the approaches in Sections 8.2 through 8.5 with a prototype built using Lrama 0.8.0. The prototype parser’s semantic actions only manipulate the name context. It builds no AST. A simplified lexical filter takes files preprocessed by GCC as input.

| Check | Result |
|---|---|
| Conflicts | Generation succeeded with `%expect 0`. LALR(1) produced 774 states. IELR(1) also produced 774 states, with no state splitting |
| Generation time | About 0.6 seconds for LALR(1) and 1.0 second for IELR(1) (Ruby 3.3.6 on a two-core virtual machine) |
| 43 J&P test files | 41 gave the expected results. The two exceptions were atomic_parenthesis.c and bitfield_declaration_ambiguity.fail.c. The parser reported a syntax error for the former in accordance with the standard (when `(` immediately follows `_Atomic`, the keyword is a type specifier). Rejecting the latter requires semantic analysis. Both the J&P README and the test descriptions (tests/tests.t) note the same behavior |
| C23 syntax (9 custom tests) | All gave the expected results. Coverage included attributes, type inference, underlying enum types, `_BitInt`, `typeof`, `nullptr`, `static_assert`, labels, empty initializers, storage classes in compound literals, `int (f)(int T)`, ambiguous parameter declarations, and rejection of K&R syntax |
| glibc 2.39 headers | The prototype parsed all 6,551 lines from about 40 headers, including stdio.h, after GCC preprocessing with `__GNUC__` undefined. We replaced `__typeof__` with `typeof` in GCC’s own stddef.h |
| Lua and zlib | The prototype parsed all 50 .c files from the latest sources on GitHub (172,538 lines after preprocessing). In GCC’s own stddef.h, we removed `__attribute__` with an empty macro and replaced `__typeof__` with `typeof`. Parsing all 50 files took about 0.2 seconds in total |
| Parsing its own source | The prototype parsed its own C source and the parser.c generated by Lrama |
| Error repair with `-e` | On a file with three syntax errors, the version without `-e` stopped at the first error and the version with `-e` reported all three |

### 8.7 Handling syntax errors

Syntax error recovery has two stages.

The first stage uses error rules in the grammar. Add `error ';'` and `error '}'` alternatives to block_item and external_declaration so the parser can skip a statement or declaration and resume parsing. During recovery, the parser may discard a symbol that pushed a scope without executing the matching pop. Attach a `%destructor` to the nonterminals that push scopes (save_context and function_definition1) to pop the scope if recovery discards the symbol.

The second stage uses Lrama’s `-e` repair mechanism. It works well for errors such as a missing `;`, where inserting a token lets parsing continue. Supply semantic values for inserted tokens with `%error-token` and use a placeholder such as `<error>` for NAME. Since repair also executes semantic actions, mark the resulting AST as containing errors and suppress secondary diagnostics for that external declaration during semantic analysis. Allow repair to be disabled with `YYERROR_RECOVERY_ENABLED` in case it leads to an incorrect parse.

Lrama generates messages of the form “syntax error, unexpected X, expecting Y” using raw token names. TYPE and VARIABLE can produce obscure messages such as “unexpected VARIABLE, expecting TYPE”. In yyerror, look up the last token returned by the lexical filter in Parser and rewrite identifier errors using the actual spelling, as in “'x' is not a type name”.

### 8.8 Building the AST

Keep the AST close to the syntax. Represent a declaration as a pair consisting of a declaration specifier sequence (DeclSpec) and a declarator. DeclSpec stores storage classes, type specifiers, qualifiers, function specifiers, alignment specifiers, and attributes in separate lists, each in source order. Represent a declarator as an identifier and a sequence of pointer, array, and function derivations ordered from the inside out. The parser builds no types. Semantic analysis constructs types, applies declarators, and checks specifier combinations.

Include AST node pointers, names (interned strings), declarators, and parameter binding logs in `%union`. Allocate AST nodes in the function arena. When the parser reduces an external declaration, it passes the AST to semantic analysis (Section 3.4). The following example shows a semantic action for an expression rule.

```yacc
additive_expression
    : multiplicative_expression
    | additive_expression '+' multiplicative_expression
        { $$ = ast_binary(p, OP_ADD, $1, $3, @$); }
    ;
```

## 9. Semantic analysis

The semantic analyzer receives the AST for one external declaration at a time from the parser, resolves names, assigns types, and checks the constraints in the standard. It inserts explicit AST nodes for all implicit conversions so that IR generation need not reapply the conversion rules.

### 9.1 Scopes and namespaces

C distinguishes four kinds of namespaces for identifiers. These cover labels, tags (struct, union, enum), members (one namespace per structure or union), and ordinary identifiers (variables, functions, typedef names, and enumeration constants). The four kinds of scope are file, block, function prototype, and function (for labels). Like the name context (Section 8.3), the symbol table uses a stack of bindings per identifier and a stack of scopes. Each binding in the symbol table holds the actual declaration (Decl).

The standard's linkage rules (6.2.2 in C17) determine whether an identifier has external, internal, or no linkage. When the same identifier is redeclared, the analyzer checks type compatibility, constructs a composite type, and updates the declaration. It associates block-scope `extern` declarations with their file-scope declarations.

### 9.2 Type representation

Each type has a Type object. Interning derived types such as pointers, arrays, functions, and atomic types ensures that identical constructions share an object. A pointer comparison then suffices to test type identity. QualType pairs a type pointer with qualifier bits for const, volatile, and restrict. Since `_Atomic` can change size and alignment, it has its own type kind (AtomicType) instead of a qualifier bit. Typedef names retain a distinct kind that references the canonical type so diagnostics can show the original name.

| Kind | Representation |
|---|---|
| Integer | bool, char, signed char, unsigned char, signed and unsigned variants of short through long long, and `_BitInt(N)` (width and signedness). A later phase will add `__int128` as a GNU extension |
| Floating point | float, double, long double (80-bit x87), and, in a later phase, `_Decimal32`, `_Decimal64`, and `_Decimal128` |
| Complex | The `_Complex` variant of each floating-point type |
| Enumeration | The underlying type (specified explicitly or inferred from the values) and a list of enumeration constants |
| `nullptr_t` | A distinct kind |
| Structure or union | A member list including flexible array members, anonymous members, and bit-fields. The analyzer computes and stores the layout |
| Array | Constant bound, incomplete, variable length (with an expression evaluated at runtime), or `[*]` |
| Function | Return type, ordered parameter types, and whether the function is variadic |

C23 improves tag compatibility by allowing a structure with the same tag and contents to be defined again in the same scope. The analyzer compares structures member by member in order, checking names, types, bit-field widths, and alignment specifiers.

In C23, every function declaration has a prototype, and `()` means the same as `(void)`. Only `-std=c17` and earlier modes treat `()` as a function without a prototype.

### 9.3 Declarations

The analyzer checks the sequence of declaration specifiers (DeclSpec) to build the base type, then applies the declarator from the inside out to form the declared type. The main checks are as follows.

- The combination of type specifiers must be one the standard permits, such as `unsigned long long int`. C23 also requires checks for `_BitInt`, `typeof`, and `auto` type inference.
- Storage-class specifiers must form a valid combination. C23 adds `constexpr` and the use of `auto` for type inference.
- A `constexpr` object requires a constant expression as its initializer. The object's type must represent the value exactly (C23 6.7.1, paragraph 5). For example, `constexpr float f = 0.1;` is invalid because float cannot represent the double value 0.1 exactly. Types containing volatile, atomic, or restrict qualifications are ineligible.
- Type inference uses the initializer's type after lvalue, array-to-pointer, and function-to-pointer conversions. The declarator must consist solely of an identifier and optional attributes.
- For an `inline` function, the analyzer determines at the end of the translation unit whether the definition is inline or external (Section 3.4).
- Taking the address of an object declared with `register` is invalid.
- `thread_local` applies only to file-scope declarations and to block-scope declarations with `static` or `extern`.

A tentative definition at file scope (`int x;`) becomes a zero-initialized definition if no definition appears by the end of the translation unit. Like GCC 10 and later, lrcc places it in .bss by default and emits a COMMON symbol only with `-fcommon`.

### 9.4 Expressions and implicit conversions

Each implicit conversion appears in the AST as an ImplicitCast node that records the kind of conversion. The kinds include the following.

- Lvalue-to-value, array-to-pointer, and function-to-pointer conversions
- Conversions between integer types, between integer and floating-point types, and between floating-point types
- Integer and pointer conversions to boolean
- Null pointer constant conversions to pointers and bitcasts between pointer types
- Conversions to void and conversions involving complex numbers

Integer promotions and the usual arithmetic conversions follow the standard, including the C23 rules for `_BitInt`. Integer promotions do not apply to `_BitInt`. A null pointer constant is an integer constant expression with value 0, such an expression cast to `void *`, or `nullptr`.

Compound assignments and `++` and `--` on atomic objects each execute as a single seq_cst atomic read-modify-write operation. Integer addition, subtraction, and bitwise operations use fetch instructions. Other operations (floating-point arithmetic, multiplication, division, and shifts) use a compare-and-swap loop.

The analyzer also follows the standard for the type of the conditional operator, pointer comparisons and arithmetic, argument conversions and default argument promotions in function calls, `_Generic` (with lvalue conversion on the controlling expression), variable length arrays in `sizeof`, `alignof`, and `typeof`, and the storage duration of compound literals. The conformance matrix (Section 17.3) links each clause to tests.

### 9.5 Constant expression evaluation

The evaluator uses arbitrary-precision integers (APInt) for all integer constant evaluation. It computes at the width of the target type, wrapping unsigned results and detecting and diagnosing signed overflow. The standard requires the value of a constant expression to be representable in its type. The same mechanism handles wide `_BitInt` constants.

lrcc incorporates Berkeley SoftFloat 3e (BSD license) for floating-point constant folding. It computes float, double, and x87 80-bit extended-precision results accurately regardless of the host's floating-point state. It also checks whether a `constexpr` value is exactly representable. Decimal floating-point support will use a separate library, to be selected later.

An address constant pairs a symbol with an offset. For static initializers, the compiler emits these pairs as relocations in the assembly. Examples include `&a[3]`, `&s.m`, and the addresses of string literals and functions.

### 9.6 Initializers

The analyzer processes initializers by advancing a cursor that points to the next subobject to initialize. It handles brace elision, designators (`.m` and `[i]`), repeated initialization of the same subobject, character array initialization from string literals (including the rules for `u8`, `u`, `U`, and `L`), and incomplete arrays whose bounds come from the initializer. If a subobject is initialized twice, the later initializer takes effect and lrcc issues a warning. Unspecified parts are zero-initialized.

The C23 empty initializer `{}` initializes every part to its default value. Even variable length arrays can be initialized with `{}`.

For objects with static storage duration, lrcc emits data as a byte sequence and relocations. For objects with automatic storage duration, it generates code to zero the entire object if needed, then store the explicitly supplied values.

### 9.7 Statements

Labels have function scope and allow forward references. The analyzer diagnoses a constraint violation if a `goto` jumps into the scope of an identifier with a variably modified type or if a `switch` jumps across the same boundary to a case label. It converts case values to the promoted type of the controlling expression of the `switch` and checks for duplicates. For `return`, it checks whether an expression is present as required by the function's void or non-void return type.

### 9.8 Attributes

For the standard attributes, `deprecated` triggers a warning at the point of use. The analyzer checks that `fallthrough` appears where the standard permits it, immediately before a case or default label of the same switch. `maybe_unused` suppresses warnings about unused entities. `nodiscard` warns when a return value is discarded and supports an optional message. For `noreturn` and `_Noreturn`, lrcc warns if any path can return and omits the function epilogue during code generation. The function type attributes `unsequenced` and `reproducible` allow the optimizer (Section 11) to combine identical calls.

Among vendor attributes, lrcc will implement those in the `gnu::` namespace as real projects require them (Section 14.4). It ignores unknown attributes and warns about them with `-Wunknown-attributes`.

## 10. Intermediate representation (IR)

The IR uses SSA form and resembles a smaller version of LLVM IR.

| Element | Contents |
|---|---|
| Types | i8, i16, i32, i64, i128, f32, f64, f80 (x87), ptr. Structures, unions, and arrays occupy regions of memory and have no value representation in the IR |
| Module | Global variables (initial values as bytes and relocations), functions, and external declarations |
| Function | Parameters and a sequence of basic blocks |
| Instructions | Arithmetic and bitwise operations, integer and floating-point comparisons, type conversions, alloca, load and store (with a volatile flag), memcpy, memset, branches, switch, ret, unreachable, call, phi, select, atomic operations (loads and stores with memory ordering, cmpxchg, read-modify-write operations, fences), variadic argument operations, stack save and restore (for variable length arrays), addresses of thread-local variables, and intrinsics (byte swaps, leading and trailing zero counts, population counts, and arithmetic with overflow checking) |

For N up to 128, `_BitInt(N)` maps to i8 through i128. For N above 128, IR generation lowers operations to computations on arrays of 64-bit words or calls to runtime functions.

At `-O0`, all local variables use alloca for storage and load and store for access. Only intermediate values in expressions become SSA values, as in Clang at `-O0`. At `-O1`, mem2reg promotes variables whose addresses are never taken to SSA values.

A separate IR pass handles ABI lowering for function calls, such as splitting structure arguments into register-sized pieces (Section 12.2). The IR verifier checks SSA dominance, types, and terminators. Debug builds run it after every pass. The compiler can dump the IR as text (`-fdump-ir`), which also serves as expected output in tests.

## 11. Optimization

lrcc optimizes only at `-O1`, enabling each pass once its correctness has been verified.

| Pass | Purpose | Notes |
|---|---|---|
| mem2reg | Promote local scalars whose addresses are never taken to SSA values | Exclude volatile variables and variables live across calls to the setjmp family of functions |
| Constant propagation and folding | Use SCCP | Skip floating-point folding wherever FENV_ACCESS is active |
| Copy propagation and dead code elimination | | Preserve volatile and atomic operations |
| Control-flow simplification | Merge basic blocks and remove unreachable blocks | |
| Improved register allocation | Use linear scan (Section 12.3) | |
| Peephole optimization | Rewrite sequences of machine instructions | |

lrcc preserves the order of floating-point operations and keeps multiplication and addition separate (FP_CONTRACT is OFF). Before enabling a pass, differential tests (Section 17.1) must confirm that results match those at `-O0`.

## 12. x86-64 backend

### 12.1 Data type sizes and alignment

Sizes and alignment follow the System V psABI.

| Type | Size (bytes) | Alignment (bytes) |
|---|---|---|
| bool, char, signed char, unsigned char | 1 | 1 |
| short | 2 | 2 |
| int, float | 4 | 4 |
| long, long long, pointer, double | 8 | 8 |
| long double (80-bit extended precision) | 16 | 16 |
| float _Complex | 8 | 4 |
| double _Complex | 16 | 8 |
| long double _Complex | 32 | 16 |
| `_BitInt(N)` (N up to 64) | Size of the smallest of char, short, int, and long that can hold the value | Same as size |
| `_BitInt(N)` (N above 64) | Multiple of 8 (number of 64-bit chunks × 8) | 8 |
| max_align_t | At least 16 | 16 |

Plain char is signed. A revision of the psABI set the alignment of `_BitInt(N)` to 8 bytes for N greater than 64.

### 12.2 Calling convention

Integer and pointer arguments go in rdi, rsi, rdx, rcx, r8, and r9. Floating-point arguments go in xmm0 through xmm7. Return values use rax and rdx or xmm0 and xmm1. A long double result uses x87 register st0.

For structures and unions of up to 16 bytes, the backend classifies each 8-byte chunk as INTEGER or SSE and passes the argument in registers if enough are available. Arguments larger than 16 bytes or classified as MEMORY go on the stack. For a MEMORY return value, the caller supplies storage and passes a hidden pointer to it in rdi. The callee returns that pointer in rax. Long double arguments go on the stack.

For N up to 64, `_BitInt(N)` follows the rules for an integer type of the same size. Types wider than 64 bits behave like structures of consecutive 64-bit chunks. Up to two chunks pass in registers as two INTEGER chunks. Three or more pass on the stack.

When calling a variadic function, the caller sets al to an upper bound on the number of vector registers used. If the callee uses `va_start`, its prologue saves rdi through r9 and xmm0 through xmm7 in a 176-byte register save area. A `va_list` is a one-element array of a structure with four fields, gp_offset, fp_offset, overflow_arg_area, and reg_save_area.

The stack pointer must be aligned to 16 bytes at the call site. The callee preserves rbx, rbp, and r12 through r15. For now, lrcc leaves the 128 bytes below the stack pointer (the red zone) unused.

ABI classification errors surface only at runtime when mixing code with GCC output. The ABI tests in Section 17.2 therefore alternate which compiler builds the caller and the callee.

### 12.3 Instruction selection and register allocation

Instruction selection replaces IR instructions with x86-64 machine instructions (MIR) that use virtual registers. It combines address calculations into the form “base + index × scale + displacement”, uses immediates wherever instructions allow them, and pairs comparisons with conditional branches. Fixed register requirements, such as division (rax and rdx), shifts (cl), and call arguments and results, use precolored virtual registers and copies into them.

Register allocation proceeds in two stages. Initially, each virtual register gets a stack slot. The backend loads it immediately before each use and stores it immediately after each definition. This simple approach reduces the risk of errors and covers Phases 1 through 5. Phase 9 replaces it with linear scan over live intervals.

To avoid allocating the x87 register stack, long double operations always load operands from memory (fld), compute the result, and store it back to memory (fstp). This approach is slow but correct, and the optimizer leaves it alone.

Stack frames always use rbp. This simplifies variable length array allocation (decrementing and aligning rsp) and makes the stack easier to trace in a debugger.

### 12.4 Position-independent code and thread-local storage

By default, lrcc emits code suitable for position-independent executables (PIE). It uses rip-relative addressing for global variables in the same translation unit, `call f@PLT` for external functions, and the GOT (`x@GOTPCREL(%rip)`) for external variables. With `-fno-pic`, direct references are allowed. With `-fPIC` (shared libraries), even non-static variables defined in the same translation unit use the GOT.

Thread-local variables defined in the executable use local-exec (`%fs:x@tpoff`). External ones use initial-exec (`x@gottpoff(%rip)`). With `-fPIC`, accesses use general-dynamic (a call to `__tls_get_addr`).

### 12.5 Atomic operations

Atomic operations on 1, 2, 4, or 8 bytes map directly to machine instructions.

| Operation | Instruction |
|---|---|
| Load | mov |
| seq_cst store | xchg |
| Read-modify-write | lock xadd for addition, a lock cmpxchg loop otherwise |
| compare-and-swap | lock cmpxchg |
| seq_cst fence | mfence |

For other sizes, lrcc calls generic libatomic functions that take a size argument, such as `__atomic_load`, and adds `-latomic` to the link command. Structures qualified with `_Atomic` follow GCC's size and alignment rules [To confirm].

### 12.6 Assembly output

The output uses GNU as AT&T syntax. Sections include .text, .data, .bss, .rodata, .tdata, .tbss, and .init_array (constructors). At the end of each file, lrcc emits `.section .note.GNU-stack,"",@progbits` to tell the linker to keep the stack non-executable. Symbols use the `.globl`, `.local`, `.weak`, `.type`, and `.size` directives.

The initial implementation of `-g` emits `.file` and `.loc` so the assembler generates line number information (DWARF .debug_line). A later phase will add variable information (.debug_info).

## 13. Bundled headers and runtime

### 13.1 Bundled headers

lrcc supplies headers that depend on compiler features or the ABI in include/. For headers with version macros specified by C23, it defines macros such as `__STDC_VERSION_STDDEF_H__` with the value 202311L.

| Header | Contents and implementation |
|---|---|
| float.h | Floating-point characteristics, including the macros added in C23 |
| limits.h | Include libc's limits.h with `#include_next`, then define `BITINT_MAXWIDTH` and any missing C23 `*_WIDTH` macros |
| stdarg.h | `va_list` (`__builtin_va_list`), `va_start` (including the C23 single-argument form), `va_arg`, `va_copy`, and `va_end`. Also support `__gnuc_va_list` and `__need___va_list` for glibc's stdio.h |
| stddef.h | Types such as `size_t`, plus `nullptr_t`, `unreachable()`, `offsetof`, and `max_align_t`. Also support partial inclusion via macros such as glibc's `__need_size_t` |
| stdatomic.h | Implement with lrcc builtins |
| stdckdint.h | Implement `ckd_add`, `ckd_sub`, and `ckd_mul` with builtins |
| stdbit.h | Use the libc header where available, as in glibc 2.39. Supply a fallback for environments such as musl that lack it |
| tgmath.h | Provide an implementation using `_Generic`. With compilers other than GCC, glibc's tgmath.h stops at `#error "Unsupported compiler; you cannot use <tgmath.h>"` (verified with glibc 2.39) |
| iso646.h, stdalign.h, stdbool.h, stdnoreturn.h | Provide only compatibility definitions, since C23 incorporates most of the contents into the language |
| stdint.h | Use `#include_next` to include libc's header in hosted environments. Supply lrcc's own definitions in freestanding environments |

### 13.2 Runtime (rt/)

The runtime provides helpers called by generated code. These cover multiplication, division, variable shifts, and conversions to and from floating point for `_BitInt` widths above 128 bits, as well as string.h functions in freestanding environments. Complex multiplication and division use the same libgcc functions as GCC and Clang (`__muldc3`, `__divdc3`, and others). As long as the system cc handles linking, it includes libgcc automatically, so rt/ only needs to supply these functions for freestanding environments.

## 14. System headers and GNU extensions with `__GNUC__` undefined by default

### 14.1 Approach

glibc headers use the presence of `__GNUC__` to decide whether to enable GNU extensions. On Ubuntu 24.04 (glibc 2.39), we preprocessed eight headers with GCC 13.3 and counted occurrences of GNU extension tokens. The headers were stdio.h, stdlib.h, string.h, math.h, pthread.h, signal.h, time.h, and stdatomic.h.

| Token | `__GNUC__` left defined | `__GNUC__` undefined |
|---|---|---|
| `__attribute__` | 989 | 0 |
| `__restrict` | 145 | 0 |
| `__extension__` | 16 | 0 |
| `__asm__` | 12 | 0 |

With `__GNUC__` undefined, glibc headers use standard C. The only remaining dependencies were `__builtin_va_list` in GCC's own stdarg.h and builtins guarded by `__has_builtin` (Section 14.2). lrcc's bundled headers and builtins can cover both. Consequently, lrcc leaves `__GNUC__` undefined by default. For real projects that need GNU extensions, `-std=gnu23` will define `__GNUC__` and related macros once all extensions in Section 14.4 are implemented.

### 14.2 Builtins

The initial implementation includes the following builtins.

| Category | Builtins |
|---|---|
| Variadic arguments | `__builtin_va_start`, `__builtin_va_arg`, `__builtin_va_end`, `__builtin_va_copy`, and the type name `__builtin_va_list` |
| stddef.h | `__builtin_offsetof`, `__builtin_unreachable` |
| stdckdint.h | `__builtin_add_overflow`, `__builtin_sub_overflow`, `__builtin_mul_overflow` (same names and semantics as GCC) |
| stdatomic.h | Atomic operations such as `__atomic_load_n`, with the same names and semantics as GCC |
| stdbit.h and byte order | `__builtin_clz`, `__builtin_clzll`, `__builtin_ctz`, `__builtin_ctzll`, `__builtin_popcount`, `__builtin_popcountll`, `__builtin_bswap16`, `__builtin_bswap32`, `__builtin_bswap64` |

`__has_builtin` returns 1 only for implemented builtins. In glibc 2.39, stdbit.h checks `__has_builtin` before using functions such as `__builtin_popcount` and falls back to standard C implementations when needed. Returning 1 for an unimplemented builtin would cause glibc headers to use it and compilation to fail.

### 14.3 Conflicts with _Float32 and related names

For compilers other than GCC 7 or later, glibc's bits/floatn-common.h defines `_Float32`, `_Float64`, `_Float32x`, and `_Float64x` with declarations such as `typedef float _Float32;` (verified with glibc 2.39). Treating those names as keywords in lrcc would turn these typedefs into syntax errors. For now, lrcc treats them as ordinary identifiers and leaves Annex H types unsupported. Future support will need a way for glibc to detect it, such as the value of `__GNUC__`.

### 14.4 Order of implementation for GNU extensions

As builds of real projects require GNU extensions, lrcc will add them in this order.

1. `__attribute__((...))` syntax. Interpret attributes as described in Section 9.8, warning about and ignoring unknown ones.
2. Alternative keyword spellings (`__typeof__`, `__inline__`, `__restrict__`, `__const__`, `__signed__`, `__volatile__`, `__extension__`, `__alignof__`)
3. `__asm__("name")` on declarations to rename symbols. glibc uses this when `__GNUC__` is defined.
4. Statement expressions `({ ... })`
5. `__int128`
6. Inline assembly (basic and extended forms with common constraints)
7. Other extensions as needed, such as zero-length arrays and addresses of labels

## 15. Implementation-defined behavior

The standard requires implementations to document implementation-defined behavior. The table summarizes the main decisions. The full list will appear in docs/impl-defined.md, organized by the items in Annex J.3.

| Item | lrcc behavior |
|---|---|
| Source and execution character sets | UTF-8 |
| Signedness of char | Signed, as in the psABI |
| Signed integer representation | Two's complement (required by C23) |
| Out-of-range conversion to a signed integer type | Wrap modulo 2^N |
| Right shift of a negative value | Arithmetic shift |
| int bit-fields without signed or unsigned | Signed |
| Enumeration type with no explicit underlying type | unsigned int or int according to the range of values, or a wider integer type if needed (same rules as GCC) |
| Constants of two or more characters, such as `'ab'` | An int with each character packed into 8 bits, as in GCC |
| wchar_t, char16_t, char32_t | UTF-32 in an int, UTF-16, and UTF-32, respectively |
| long double | x87 80-bit extended precision (16 bytes) |
| FLT_EVAL_METHOD | 0 (SSE evaluates expressions at the precision of their types) |
| Rounding of floating-point constants | Correct rounding to nearest, ties to even |
| BITINT_MAXWIDTH | 65535 |
| Number of significant characters in identifiers | Unlimited |
| Unknown `#pragma` | Ignore and issue a warning |
| `#include` search order | Section 6.6 |

## 16. Diagnostics

Diagnostics have three severity levels, error, warning, and note. lrcc supports `-Werror`, `-W<name>`, `-Wno-<name>`, `-pedantic` (warn on extensions), and `-pedantic-errors`. Syntax and constraint violations are errors by default. The standard requires at least one diagnostic for such violations. Undefined behavior detectable at translation time receives an error or warning as appropriate.

Semantic analysis tests use a `-verify` mode with Clang's syntax. Source annotations can specify `// expected-error {{...}}`, `// expected-warning {{...}}`, `// expected-note {{...}}`, or `// expected-no-diagnostics`. lrcc compares these expectations with the diagnostics it emits and returns a failure status on any mismatch.

## 17. Testing and conformance

### 17.1 Test levels

| Level | Coverage | Tools |
|---|---|---|
| Unit tests | Core infrastructure, arbitrary-precision integers, software floating point, and the name context | Small test runner written in C |
| Preprocessing | Compare `-E` output with expected results for examples from the standard, C23 directives, and `#embed` | tools/run_tests.rb |
| Syntax | Run the J&P tests and C23 syntax tests. Check that `-fsyntax-only` parses a corpus of real code (glibc headers, Lua, zlib, SQLite, and others) without errors. Compare AST dumps (`-fdump-ast`) with expected output | tools/run_tests.rb |
| Semantic analysis | Use `-verify` with valid and invalid examples for each constraint | lrcc -verify |
| Execution | Compile and run small programs and check exit status and output | tools/run_tests.rb |
| ABI | Section 17.2 | tools/gen_abi_tests.rb and gcc-14 |
| External test suites | c-testsuite, GCC's gcc.c-torture/execute, and the GCC and Clang C23 tests (c23-*.c in gcc.dg and clang/test/C/C23). Fetch tests under licenses such as the GPL at test time and keep them out of the repository | Download script |
| Differential testing | Compile programs generated by Csmith or YARPGen with lrcc and GCC and compare their output (checksums). Reduce discrepancies with C-Vise | Nightly CI |
| Fuzzing | Use libFuzzer to check the preprocessor and parser for crashes and infinite loops | clang -fsanitize=fuzzer |
| Real projects | Build Lua, zlib, SQLite, and other projects and run their own tests | Phase 8 of the implementation guide |
| Self-hosting | Section 17.4 | Makefile |

### 17.2 ABI tests

Programs built entirely with lrcc can hide ABI errors when the caller and callee make the same mistake. tools/gen_abi_tests.rb generates function declarations with random combinations of argument and return types, then generates separate files for the caller and callee. The types include integers, floating-point types, long double, complex numbers, `_BitInt`, and structures and unions of various sizes and layouts. The tests also cover variadic arguments. Each side is compiled with both lrcc and gcc-14. The tests link all four combinations and compare the received values byte for byte.

### 17.3 Mapping tests to clauses of the standard

spec/constraints.yml lists every paragraph under "Constraints" in N3220. Each entry records the paragraph's location, a summary, the corresponding diagnostic ID (diag.def), and test files with valid and invalid examples. tools/conformance.rb lists entries missing a diagnostic or test. The same format applies to the list of C23 features (spec/features.yml, based on Appendix B) and the list of implementation-defined behaviors (spec/impl-defined.yml).

Conformance work is complete when every constraint paragraph links to at least one diagnostic and tests for both valid and invalid examples. For undefined and unspecified behavior, the standard requires no diagnostic, so the project only records how lrcc behaves.

### 17.4 Self-hosting

The lrcc binary built with gcc-14 is stage1. Building lrcc with stage1 produces stage2, and building it with stage2 produces stage3. Verify that stage2 and stage3 emit byte-for-byte identical assembly for every input and that the entire test suite passes with stage2. lrcc must also compile the parser.c generated by Lrama. The prototype parser has already successfully parsed the generated parser.c.

Reproducible output requires lrcc to be independent of pointer values and hash table traversal order. Tables that affect output preserve insertion order.

### 17.5 CI

CI runs the following checks on every push.

- Builds with both gcc-14 and clang
- Parser generation from the grammar, including the `%expect 0` check
- Unit, preprocessing, syntax, semantic analysis, and execution tests
- A small subset of the ABI tests
- Tests on builds with AddressSanitizer and UndefinedBehaviorSanitizer

Nightly CI runs the external test suites, differential testing for one hour, fuzzing for one hour, builds and tests of real projects, and self-hosting checks.

## 18. Performance and resource use

The prototype parser is already fast enough (Section 8.6), so semantic analysis and code generation will determine overall speed. The target, measured in CI, is to compile the SQLite amalgamation (a single file of over 200,000 lines) at `-O0` in at most 10 seconds using at most 1 GB of memory. The author chose these figures as provisional targets and will revise them based on measurements.

lrcc generally imposes no fixed limits beyond available memory. To prevent deeply nested input from overflowing the C stack, semantic analysis limits recursion depth and issues a diagnostic when the limit is exceeded. The stack limit for the Lrama-generated parser (YYMAXDEPTH, 10000 by default) increases to 100000 to accommodate deeply nested machine-generated code.

## 19. Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| Misclassification of typedef names | Valid programs trigger syntax errors or parse with the wrong meaning | Run the J&P tests, lrcc's own tests, and the real code corpus on every CI run. Provide an option (`--trace-ctx`) to trace name context operations |
| ABI mismatch | Runtime failures when linking against libraries compiled with GCC | Run ABI tests (Section 17.2) on every CI run |
| Handling long double | x87 support is complex | Restrict code generation to simple operations through memory and leave them unoptimized |
| Wide `_BitInt` types | Arithmetic and constant evaluation are expensive | Use registers for widths up to 128 bits and runtime functions for wider types. Use arbitrary-precision integers for constant evaluation |
| Decimal floating point | Substantial implementation effort | Defer this conditional feature and leave its feature-test macro undefined until then |
| Changes to glibc headers | Newer glibc releases introduce more syntax that lrcc cannot parse | Include preprocessing and parsing tests with newer glibc releases in CI |
| Lrama bugs or changes in behavior | Generation fails or its output changes | Pin the version. Review diffs of the generated files and reports on upgrades (see the implementation guide). Document workarounds for issues such as the counterexample output bug (Section 4.2) |
| Misreading the standard | The implementation falls short of conformance without anyone noticing | Maintain the conformance matrix (Section 17.3), run GCC and Clang tests, and review WG14 issues |
| Growing demand for GNU extensions | Delays to the original goals | Add only extensions that real projects demonstrably need, in the order given in Section 14.4 |

## 20. Future extensions

The next revision of C (C2y) is at the working draft stage. The WG14 document log lists N3886 from May 2026 as the latest working draft. As of December 2026, Wikipedia's C2Y article lists the following among the language features in the working draft.

- `_Countof`
- Declarations in `if` statements
- Case ranges (`case 1 ... 3:`)
- Named loops to specify the target of break and continue
- Octal numbers starting with `0o` and delimited escapes `\o{}`, `\x{}`, and `\u{}`
- `__COUNTER__`

Work on `defer` is proceeding separately as a Technical Specification (TS), described in N3853 (March 2026). All these features are subject to change, so lrcc will enable them under `-std=c2y` once the standard stabilizes. The grammar will need conflict checks for case ranges (labels containing ELLIPSIS) and declarations in `if` statements.

Replacing TargetInfo and the ABI lowering pass should make it possible to target AArch64 and RISC-V. Variable debug information (.debug_info) and optimizations equivalent to `-O2` will be considered once conformance work is complete.

## 21. References

- ISO/IEC 9899:2024 (C23): https://www.iso.org/standard/82075.html
- N3220 (the public draft closest to C23): https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf
- N3221 (editor's report for N3220): https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3221.htm
- WG14 document log: https://www.open-std.org/jtc1/sc22/wg14/www/wg14_document_log
- WG14 issue 1040 (freestanding headers): https://open-std.org/JTC1/SC22/WG14/issues/c23/issue1040.html
- C23 overview on cppreference: https://www.cppreference.com/w/c/23.html
- N3007 (type inference): https://open-std.org/JTC1/SC22/WG14/www/docs/n3007.htm
- N3017 (#embed): https://open-std.org/JTC1/SC22/WG14/www/docs/n3017.htm
- Lrama: https://github.com/ruby/lrama / documentation: https://ruby.github.io/lrama/ / gem: https://rubygems.org/gems/lrama
- Jourdan, Pottier, "A Simple, Possibly Correct LR Parser for C11", ACM TOPLAS 39(4), 2017: https://hal.archives-ouvertes.fr/hal-01633123
- C11parser (implementation and tests from the paper above): https://github.com/jhjourdan/C11parser
- x86-64 psABI: https://gitlab.com/x86-psABIs/x86-64-ABI
- Changes to GCC's `__has_c_attribute` values: https://inbox.sourceware.org/gcc-patches/ca8b8c9a-1866-b95d-8b93-9d57885de5f@codesourcery.com/
- C2Y (Wikipedia): https://en.wikipedia.org/wiki/C2Y_(C_standard_revision)
- Berkeley SoftFloat: http://www.jhauser.us/arithmetic/SoftFloat.html
- chibicc: https://github.com/rui314/chibicc
- c-testsuite: https://github.com/c-testsuite/c-testsuite
- Csmith: https://github.com/csmith-project/csmith / YARPGen: https://github.com/intel/yarpgen / C-Vise: https://github.com/marxin/cvise

## Appendix A. Grammar excerpts verified in the prototype

These excerpts highlight key design choices in the prototype grammar from Section 8.6. The full prototype grammar (about 700 lines) adds rules for expressions, statements, initializers, and attributes. It generates a parser with no conflicts under `%expect 0`. The semantic actions only manipulate the name context and leave AST construction out. Section A.7 alone condenses the prototype's lexical filter for readability.

### A.1 Declarations

```yacc
%code requires {
#include "proto.h"   /* Parser, Decltor, Capture, location types (Section 5.3), etc. */
}
%code provides {
int yylex(YYSTYPE *lval, YYLTYPE *lloc, Parser *p);
void yyerror(YYLTYPE *lloc, Parser *p, const char *msg);
}

%expect 0
%locations
%parse-param {Parser *p}
%lex-param {Parser *p}

%union {
    const char *name;
    Decltor *decl;
    Capture *cap;
}

%token <name> NAME
%token TYPE VARIABLE
%token CONSTANT STRING_LITERAL
%token ATTR_OPEN "[["
%token ENUM_COLON ATOMIC_TS
%token PTR "->" ELLIPSIS "..." COLONCOLON "::"
/* Other punctuators and keywords omitted. Rules use token names in place of aliases. */

%type <name> typedef_name var_name general_identifier enumeration_constant
%type <decl> declarator direct_declarator declarator_varname declarator_typedefname
%type <decl> declarator_p inner_declarator_p direct_declarator_p direct_declarator_p_nt
%type <decl> function_definition1
%type <cap> parameter_type_list scoped_parameter_type_list
%type <cap> opt_scoped_parameter_type_list capture

%nonassoc below_ELSE
%nonassoc ELSE

/* Define a right-recursive list because list(X) in Lrama's stdlib is left-recursive. */
%rule rlist(X): %empty
              | X rlist(X)
              ;
%rule list_eq1(A, B): A rlist(B)
                    | B list_eq1(A, B)
                    ;
%rule list_ge1(A, B): A rlist(B)
                    | A list_ge1(A, B)
                    | B list_ge1(A, B)
                    ;
%rule list_eq1_eq1(A, B, C): A list_eq1(B, C)
                           | B list_eq1(A, C)
                           | C list_eq1_eq1(A, B, C)
                           ;
%rule list_eq1_ge1(A, B, C): A list_ge1(B, C)
                           | B list_eq1(A, C)
                           | B list_eq1_ge1(A, B, C)
                           | C list_eq1_ge1(A, B, C)
                           ;
/* Constructs that open a scope (blocks, selection statements, iteration statements, etc.) */
%rule scoped(X): save_context X { ctx_pop(p); }
               ;
```

### A.2 Identifiers and the name context

```yacc
typedef_name: NAME TYPE { $$ = $1; } ;
var_name: NAME VARIABLE { $$ = $1; } ;
typedef_name_spec: typedef_name ;
general_identifier
    : typedef_name { $$ = $1; }
    | var_name     { $$ = $1; }
    ;
save_context: %empty { ctx_push(p); } ;
capture: %empty { $$ = ctx_capture(p); } ;

declarator_varname: declarator { ctx_declare(p, $1->id, NK_VAR); $$ = $1; } ;
declarator_typedefname: declarator { ctx_declare(p, $1->id, NK_TYPEDEF); $$ = $1; } ;
```

### A.3 Declarations and type inference

```yacc
declaration
    : declaration_specifiers opt_init_declarator_list_varname ';'
    | attribute_specifier_sequence declaration_specifiers init_declarator_list_varname ';'
    | declaration_specifiers_typedef opt_init_declarator_list_typedefname ';'
    | attribute_specifier_sequence declaration_specifiers_typedef
          init_declarator_list_typedefname ';'
    | inferred_declaration
    | static_assert_declaration
    | enum_forward_declaration
    | attribute_specifier_sequence ';'            /* Attribute declaration */
    ;

/* Type inference uses specifiers without a type specifier followed by a variable name.
   Accepting only NAME VARIABLE avoids a conflict with NAME TYPE as a type specifier (C23 6.7.9, paragraph 3). */
inferred_declaration
    : declaration_specifier inferred_declaration
    | declaration_specifier inferred_init_declarator_list ';'
    | declaration_specifier attribute_specifier_sequence inferred_init_declarator_list ';'
    ;
inferred_init_declarator_list
    : inferred_init_declarator
    | inferred_init_declarator_list ',' inferred_init_declarator
    ;
inferred_init_declarator: inferred_declarator '=' c_initializer ;
inferred_declarator: var_name opt_attrs { ctx_declare(p, $1, NK_VAR); } ;

declaration_specifier
    : storage_class_specifier
    | type_qualifier
    | function_specifier
    | alignment_specifier
    ;
declaration_specifiers
    : list_eq1(type_specifier_unique, declaration_specifier) opt_attrs
    | list_ge1(type_specifier_nonunique, declaration_specifier) opt_attrs
    ;
declaration_specifiers_typedef
    : list_eq1_eq1(TYPEDEF, type_specifier_unique, declaration_specifier) opt_attrs
    | list_eq1_ge1(TYPEDEF, type_specifier_nonunique, declaration_specifier) opt_attrs
    ;
storage_class_specifier: EXTERN | STATIC | THREAD_LOCAL | AUTO | REGISTER | CONSTEXPR ;
type_specifier_nonunique
    : CHAR | SHORT | INT | LONG | FLOAT | DOUBLE | SIGNED | UNSIGNED | COMPLEX
    | BITINT '(' constant_expression ')'
    ;
type_specifier_unique
    : VOID | BOOL | DECIMAL32 | DECIMAL64 | DECIMAL128
    | atomic_type_specifier
    | struct_or_union_specifier
    | enum_specifier
    | typedef_name_spec
    | typeof_specifier
    ;
```

### A.4 Enumerations

```yacc
enum_specifier
    : ENUM opt_attrs enum_body
    | ENUM opt_attrs general_identifier enum_body
    | ENUM opt_attrs general_identifier
    ;
enum_body
    : '{' enumerator_list opt_comma '}'
    | ENUM_COLON enum_type_specifier_list '{' enumerator_list opt_comma '}'
    ;
/* A bodyless enum E : T is valid only as a standalone declaration. */
enum_forward_declaration
    : ENUM opt_attrs general_identifier ENUM_COLON enum_type_specifier_list ';'
    ;
/* The underlying type list excludes struct, union, and enum specifiers and attributes. */
enum_type_specifier_list
    : list_eq1(enum_type_unique, type_qualifier)
    | list_ge1(type_specifier_nonunique, type_qualifier)
    ;
enum_type_unique: typedef_name_spec | BOOL | typeof_specifier ;
enumerator
    : enumeration_constant opt_attrs                         { ctx_declare(p, $1, NK_VAR); }
    | enumeration_constant opt_attrs '=' constant_expression { ctx_declare(p, $1, NK_VAR); }
    ;
enumeration_constant: general_identifier { $$ = $1; } ;
```

### A.5 Declarators and parameters

```yacc
declarator
    : direct_declarator          { $$ = $1; }          /* Parentheses alone preserve the kind. */
    | pointer direct_declarator  { $$ = dk_other($2); }
    ;
direct_declarator
    : general_identifier opt_attrs                  { $$ = dk_ident($1); }
    | '(' save_context declarator ')'               { ctx_pop(p); $$ = $3; }
    | direct_declarator array_suffix opt_attrs      { $$ = dk_other($1); }
    | direct_declarator '(' opt_scoped_parameter_type_list ')' opt_attrs
                                                    { $$ = dk_func($1, $3); }
    ;
opt_scoped_parameter_type_list
    : %empty                 { $$ = NULL; }
    | scoped_parameter_type_list  { $$ = $1; }
    ;
scoped_parameter_type_list
    : save_context parameter_type_list { ctx_pop(p); $$ = $2; }
    ;
parameter_type_list
    : parameter_list capture                 { $$ = $2; }
    | parameter_list ',' ELLIPSIS capture    { $$ = $4; }
    | ELLIPSIS capture                       { $$ = $2; }   /* C23: f(...) */
    ;
parameter_declaration
    : declaration_specifiers declarator_p
    | attribute_specifier_sequence declaration_specifiers declarator_p
    | declaration_specifiers opt_abstract_declarator
    | attribute_specifier_sequence declaration_specifiers opt_abstract_declarator
    ;

/* Parameter declarators resolve the ambiguity in C17 6.7.6.3, paragraph 11 without conflicts.
   Inside parentheses, the leading name must be a variable name. */
declarator_p
    : direct_declarator_p              { ctx_declare(p, $1->id, NK_VAR); $$ = $1; }
    | pointer direct_declarator_p      { ctx_declare(p, $2->id, NK_VAR); $$ = dk_other($2); }
    ;
inner_declarator_p
    : direct_declarator_p_nt           { $$ = $1; }
    | pointer direct_declarator_p      { $$ = dk_other($2); }
    ;
direct_declarator_p
    : general_identifier opt_attrs                      { $$ = dk_ident($1); }
    | '(' save_context inner_declarator_p ')'           { ctx_pop(p); $$ = $3; }
    | direct_declarator_p array_suffix opt_attrs        { $$ = dk_other($1); }
    | direct_declarator_p '(' opt_scoped_parameter_type_list ')' opt_attrs
                                                        { $$ = dk_func($1, $3); }
    ;
direct_declarator_p_nt
    : var_name opt_attrs                                { $$ = dk_ident($1); }
    | '(' save_context inner_declarator_p ')'           { ctx_pop(p); $$ = $3; }
    | direct_declarator_p_nt array_suffix opt_attrs     { $$ = dk_other($1); }
    | direct_declarator_p_nt '(' opt_scoped_parameter_type_list ')' opt_attrs
                                                        { $$ = dk_func($1, $3); }
    ;
```

### A.6 Statements and function definitions

```yacc
unlabeled_statement
    : expression_statement
    | primary_block
    | attribute_specifier_sequence primary_block
    | jump_statement
    | attribute_specifier_sequence jump_statement
    ;
primary_block
    : scoped(compound_statement)
    | scoped(selection_statement)
    | scoped(iteration_statement)
    ;
label     /* Separate alternatives with and without attributes avoid an empty rule before NAME. */
    : general_identifier ':'
    | attribute_specifier_sequence general_identifier ':'
    | CASE constant_expression ':'
    | attribute_specifier_sequence CASE constant_expression ':'
    | DEFAULT ':'
    | attribute_specifier_sequence DEFAULT ':'
    ;
labeled_statement: label statement ;
block_item
    : declaration
    | unlabeled_statement
    | label
    | error ';'
    ;

function_definition1
    : declaration_specifiers declarator_varname
        {
          /* Bring the parameters and function name into the scope of the body. */
          ctx_push(p);
          if ($2->kind == DK_FUNC) ctx_replay(p, $2->params);
          ctx_declare(p, $2->id, NK_VAR);
          $$ = $2;
        }
    | attribute_specifier_sequence declaration_specifiers declarator_varname
        {
          ctx_push(p);
          if ($3->kind == DK_FUNC) ctx_replay(p, $3->params);
          ctx_declare(p, $3->id, NK_VAR);
          $$ = $3;
        }
    ;
function_definition
    : function_definition1 compound_statement { ctx_pop(p); }
    ;
```

### A.7 Core of the lexical filter

```c
int yylex(YYSTYPE *lval, YYLTYPE *lloc, Parser *p) {
    if (p->pending_class) {            /* Classify the name on the call after NAME. */
        p->pending_class = false;
        *lloc = p->pending_loc;
        return ctx_is_typedef(p, p->pending_name) ? TYPE : VARIABLE;
    }
    RawTok t = next_raw(p);
    set_loc(lloc, t);
    int kind = t.kind;

    if (kind == '[' && peek_raw(p, 0).kind == '[') {        /* [[ starts an attribute. */
        next_raw(p);
        kind = ATTR_OPEN;
    } else if (kind == ATOMIC && peek_raw(p, 0).kind == '(') {
        kind = ATOMIC_TS;                                   /* _Atomic( is a type specifier. */
    }
    kind = track_enum_colon(p, kind);   /* enum [attributes] name : type → ENUM_COLON */

    if (kind == NAME) {
        lval->name = t.text;
        p->pending_class = true;
        p->pending_name = t.text;
        p->pending_loc = *lloc;
    }
    return kind;
}
```

## Appendix B. C23 feature matrix

Phase numbers follow the implementation guide (P1 to P10). “Syntax” covers the parser and lexical filter, “Semantics” means semantic analysis, and “PP” means the preprocessor.

| Feature | Component | Phase |
|---|---|---|
| New keywords (bool, true, false, alignas, alignof, static_assert, thread_local, constexpr, typeof, typeof_unqual, nullptr) and legacy spellings | Syntax | P2 |
| Attribute syntax | Syntax | P2 |
| Standard attribute semantics (deprecated, fallthrough, maybe_unused, nodiscard, noreturn, unsequenced, reproducible) | Semantics | P7 |
| Support for duplicate attributes | Semantics | P7 |
| Type inference with `auto` | Syntax (P2), semantics | P7 |
| `constexpr` objects | Semantics, constant evaluation | P7 |
| `typeof`, `typeof_unqual` | Syntax (P2), semantics | P4 |
| `nullptr` and `nullptr_t` | Semantics, bundled headers | P4 |
| `_BitInt(N)`, `wb` and `uwb` suffixes, BITINT_MAXWIDTH | Lexical filter, semantics, IR, runtime | P5 (up to 64 bits), P7 (all widths) |
| Binary constants with `0b` | Lexical filter | P4 |
| Digit separator `'` | PP, lexical filter | P3 |
| `u8` character constants and the type of `u8` strings | Lexical filter, semantics | P4 |
| Identifiers based on UAX #31 | PP, tools/gen_unicode.rb | P7 |
| Empty initializer `{}` | Syntax, semantics | P4 |
| Labels before declarations and at the end of a block | Syntax (P2), semantics | P4 |
| Unnamed parameters in function definitions | Semantics | P4 |
| Removal of K&R syntax and the meaning of `()` | Syntax (P2), semantics | P4 |
| `f(...)` and single-argument `va_start` | Syntax, bundled headers, backend | P5 |
| Compound literals with storage-class specifiers | Syntax (P2), semantics | P7 |
| Underlying types of enumerations and enumeration constants outside the range of int | Lexical filter, syntax (P2), semantics | P7 |
| Improved tag compatibility | Semantics | P7 |
| Single-argument `static_assert` | Syntax (P2), semantics | P4 |
| Identical qualification of arrays and their elements | Semantics | P7 |
| Mandatory two's complement representation | Semantics, constant evaluation | P4 |
| Mandatory support for variably modified types | Semantics, IR | P5 |
| `#elifdef`, `#elifndef`, `#warning` | PP | P3 |
| `#embed`, `__has_embed` | PP, lexical filter | P3 (performance improvements in P9) |
| `__has_include`, `__has_c_attribute` | PP | P3 |
| `__VA_OPT__` | PP | P3 |
| true and false in `#if` | PP | P3 |
| Removal of trigraphs | PP | P3 |
| stdbit.h, stdckdint.h | Bundled headers, builtins | P7 |
| `unreachable()` and `nullptr_t` in stddef.h | Bundled headers | P4 |
| Per-header `__STDC_VERSION_*_H__` macros | Bundled headers | P7 |
| `#pragma STDC FENV_ROUND`, `FENV_DEC_ROUND` | PP, IR, backend | P10 |
| Decimal floating point | All components | P10 or later (conditional feature) |

