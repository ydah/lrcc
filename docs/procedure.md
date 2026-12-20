# lrcc implementation guide (building a C23-conforming C compiler with Lrama)

- Version 0.1 (first edition)
- Created December 20, 2026
- For developers implementing lrcc
- See the design document (`design.md`) for details and design rationale.
- lrcc is a working name.

This guide walks lrcc developers through each phase from environment setup to C23 conformance and explains when each phase is complete.

## Ground rules

1. After changing the grammar (src/parse/c23.y), run `make parser` and check that Lrama generates the parser with zero conflicts (`%expect 0`) before committing.
2. When implementing a feature, write a test first (a `-verify` test or a runtime test) and update the status in the conformance matrix (spec/).
3. Pin the Lrama version in Gemfile.lock. Do not commit generated files (build/gen/).
4. Meet all completion criteria for each phase before moving on.

Start with “Overview”, “Environment setup”, and “Repository setup”. Read the sections for phases 1–10 as you start each phase. Refer to “Recurring tasks”, “Troubleshooting”, and “Glossary” as needed.

## Overview

| Phase | Work | Expected outcome | Estimated time |
|---|---|---|---|
| P0 | Set up the environment and repository, then practice using Lrama | CI runs and Lrama can generate a parser from the grammar | 2–3 days |
| P1 | Connect all stages in a minimal compiler | lrcc can compile `int main(void){return 6*7;}` and the program runs | 1–2 weeks |
| P2 | Parsing and the AST | lrcc can parse all C23 syntax and dump the AST | 3–5 weeks |
| P3 | Preprocessor | lrcc implements all C23 preprocessing features | 3–5 weeks |
| P4 | Semantic analysis and basic code generation | Programs that use integers, pointers, arrays, and structs run correctly | 8–12 weeks |
| P5 | ABI, floating point, and remaining types | The ABI matches GCC's. Floating point, variadic functions, variable-length arrays, and thread-local storage work | 6–10 weeks |
| P6 | Self-hosting | lrcc can compile itself and stage2 and stage3 produce identical output | 1–3 weeks |
| P7 | Finish C23 features | lrcc supports the features in Appendix B of the design document | 6–10 weeks |
| P8 | Real-world projects and GNU extensions | Lua, zlib, SQLite, and other projects build and pass their tests | 4–8 weeks |
| P9 | Optimization | Differential tests of programs compiled with `-O1` match the results from gcc-14 | 4–8 weeks |
| P10 | Complete conformance work and release | The constraint matrix is complete and the distribution is ready | 4–8 weeks |

The author estimates that one developer with compiler development experience working full time would need about 1 to 1.5 years in total. The schedule depends heavily on experience and available time. It excludes optional decimal floating-point support.

## Environment setup (P0)

### Prerequisites

| Tool | Version | Purpose |
|---|---|---|
| Linux (x86-64) | This guide assumes Ubuntu 24.04 | Development and target platform |
| Ruby | 3.1 or later | Run Lrama and helper tools |
| Bundler | Bundled with Ruby | Pin the Lrama version |
| Lrama | Git revision in Gemfile.lock | Generate both parsers |
| GCC | 14 or later | Build lrcc and serve as the reference compiler. GCC 13 does not accept `-std=c23` |
| Clang | 18 or later | Second reference compiler and fuzzing |
| binutils, make, git, gdb | Distribution packages | Assemble, link, build, and debug |

### Steps

1. Install the packages. Ubuntu 24.04 provides gcc-14 in the universe repository.
   ```sh
   sudo apt update
   sudo apt install build-essential gcc-14 clang binutils make git gdb ruby ruby-dev
   ```
2. Check the Ruby version. If it predates 3.1, install a newer Ruby with rbenv or a similar tool.
   ```sh
   ruby -v
   ```
3. Use the repository's Gemfile and Gemfile.lock. The compiler needs Lrama features added after the 0.8.0 release.
4. Install Lrama and the syntax diagram generator.
   ```sh
   bundle config set --local path vendor/bundle
   bundle install
   bundle exec lrama --version      # Prints lrama 0.8.0
   ```
5. Check that GCC 14 accepts C23. Expect no output.
   ```sh
   gcc-14 -std=c23 -fsyntax-only -x c /dev/null
   ```

### Completion criteria

- `bundle info lrama` identifies the Git revision recorded in Gemfile.lock. The version string alone cannot distinguish it from the 0.8.0 release.
- `gcc-14 -std=c23` works.
- You have committed Gemfile.lock.

## Repository setup (P0)

### Directory layout

```
lrcc/
├── Gemfile, Gemfile.lock
├── Makefile
├── docs/             design.md, procedure.md, impl-defined.md
├── include/          Bundled headers (stddef.h, stdarg.h, tgmath.h, etc.)
├── rt/               Runtime
├── spec/             constraints.yml, features.yml, impl-defined.yml
├── src/
│   ├── driver/
│   ├── support/
│   ├── pp/           expr.y, pp.c, macro.c, token.c
│   ├── parse/        c23.y, lexer.c, namectx.c, ast.c
│   ├── sema/
│   ├── ir/
│   ├── opt/
│   └── target/x86_64/
├── tests/
│   ├── grammar/  pp/  parse/  sema/  run/  abi/
│   └── external/     Downloaded external test suites (add to .gitignore)
├── tools/            Ruby helper tools
└── build/            Generated files (add to .gitignore)
```

### Makefile essentials

Run `make parser` to generate C code and state reports for both grammars.
The [Makefile](../Makefile) also generates a header for the C lexer.
The preprocessing lexer lives in the epilogue of `src/pp/expr.y` and needs no separate generated header.

- Keep `.DELETE_ON_ERROR:`. Lrama writes parser.c before failing on conflicts. Without this rule, a broken parser.c remains on disk.
- Keep `-W`. If you forget `%expect`, this is the only way to catch conflicts.
- Keep `-I.`. The generated parser.c uses the exact path passed to `--header` in `#include "build/gen/parser.h"`.
- Set `LANG=C.UTF-8` if the grammar file contains Japanese comments. Otherwise, Lrama stops with “invalid byte sequence in US-ASCII”.

### .gitignore

```
build/
vendor/bundle/
tests/external/
```

### CI

This minimal CI configuration uses GitHub Actions. Use the latest versions of the actions when you set it up.

```yaml
name: ci
on: [push, pull_request]
jobs:
  build:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - uses: ruby/setup-ruby@v1
        with:
          ruby-version: "3.3"
          bundler-cache: true
      - run: sudo apt-get update && sudo apt-get install -y gcc-14 clang
      - run: make
      - run: make test
```

### Completion criteria

- `make parser` creates parser.c, parser.h, parser.output, expr.c, and expr.output in build/gen/.
- `make grammar-check` checks both automata, the token sequences in tests/grammar/, and the generated preprocessing conditions.
- `make test` runs, even if the test suite is still empty.
- CI passes.

## Practice with Lrama (P0, optional)

If you are new to Lrama, build a small calculator before working on the actual grammar. This exercise covers pure parsers, location tracking, `%rule`, error rules, and how to read state reports.

1. Put the following grammar in tools/sandbox/calc.y.
   ```yacc
   %{
   #include <ctype.h>
   #include <stdio.h>
   #include <stdlib.h>
   %}
   %code requires {
   typedef struct Lexer { const char *s; int line, col; } Lexer;
   }
   %code provides {
   int yylex(YYSTYPE *lval, YYLTYPE *lloc, Lexer *lx);
   void yyerror(YYLTYPE *lloc, Lexer *lx, const char *msg);
   }

   %expect 0
   %locations
   %parse-param {Lexer *lx}
   %lex-param {Lexer *lx}

   %union { long num; }
   %token <num> NUM
   %type <num> expr
   %left '+' '-'
   %left '*' '/'

   /* Parameterized rule with a tag on the definition */
   %rule paren(X) <num>: '(' X ')' { $$ = $2; }
                       ;
   %%

   input: %empty
        | input line
        ;
   line: expr '\n'  { printf("= %ld (cols %d-%d)\n", $1, @1.first_column, @1.last_column); }
       | error '\n' { yyerrok; }
       ;
   expr: NUM
       | expr '+' expr { $$ = $1 + $3; }
       | expr '-' expr { $$ = $1 - $3; }
       | expr '*' expr { $$ = $1 * $3; }
       | expr '/' expr { $$ = $3 ? $1 / $3 : 0; }
       | paren(expr)
       ;
   %%

   int yylex(YYSTYPE *lval, YYLTYPE *lloc, Lexer *lx) {
       while (*lx->s == ' ') { lx->s++; lx->col++; }
       lloc->first_line = lloc->last_line = lx->line;
       lloc->first_column = lx->col;
       int c = *lx->s;
       if (c == '\0') return 0;                 /* End of input */
       if (isdigit(c)) {
           char *end;
           lval->num = strtol(lx->s, &end, 10);
           lx->col += (int)(end - lx->s);
           lx->s = end;
       } else {
           lx->s++;
           lx->col++;
           if (c == '\n') { lx->line++; lx->col = 1; }
       }
       lloc->last_column = lx->col - 1;
       return isdigit(c) ? NUM : c;
   }

   void yyerror(YYLTYPE *lloc, Lexer *lx, const char *msg) {
       (void)lx;
       fprintf(stderr, "%d:%d: %s\n", lloc->first_line, lloc->first_column, msg);
   }

   int main(void) {
       Lexer lx = { "1+2*3\n(1+2)*3\n4 + * 5\n10/3\n", 1, 1 };
       return yyparse(&lx);
   }
   ```
2. Generate and run the parser. The error rule skips the syntax error on line 3 so the calculator still evaluates line 4. Lines from standard output and standard error may appear in a different order.
   ```sh
   LANG=C.UTF-8 bundle exec lrama -W -o calc.c calc.y
   gcc-14 -std=c17 -Wall -o calc calc.c && ./calc
   # 3:5: syntax error, unexpected '*', expecting NUM or '('
   # = 7 (cols 1-5)
   # = 9 (cols 1-7)
   # = 3 (cols 1-4)
   ```
3. Introduce conflicts on purpose. Delete the `%left '+' '-'` line and regenerate the parser. Lrama prints “shift/reduce conflicts: 12 found, 0 expected” and exits with status 1.
4. Generate a state report and locate the conflicts. The report starts with entries such as `State 17 conflicts: 2 shift/reduce`. Each affected state lists the conflict, such as `Conflict on '+'. shift/reduce(expr)`, and the state that supplied the lookahead.
   ```sh
   LANG=C.UTF-8 bundle exec lrama -W -o calc.c -r states,solved --report-file=calc.output calc.y
   ```
5. Restore the deleted line.

The RubyGems release of Lrama 0.8.0 differs from Bison in several ways. The Git revision in Gemfile.lock supports both string aliases in rules and `api.prefix`. See [the preprocessing expression grammar](../src/pp/expr.y) for both features.

| Task | How to do it in Lrama 0.8.0 |
|---|---|
| Use a string alias such as `"->"` in a rule | Lrama stops with an internal error. Use the token name (PTR) instead. |
| Put #include in the implementation | Lrama does not support unqualified `%code { }`. Put `%{ %}` at the start of the declarations section. |
| Write an empty rule | Use `%empty`. Omitting it triggers a warning with `-W`. |
| Change the generated parser's function names (`api.prefix`) | Lrama does not support this. Use only one Lrama parser per program. |
| View counterexamples for conflicts | `-r counterexamples` triggered an internal error with the prototype lrcc grammar. Inspect the `-r states,solved` report. |

## Phase 1 – Connect all stages in a minimal compiler

Implement just enough of each stage to compile and run a program containing `return 6*7;`. Later phases will extend each stage. Leave register allocation and optimization for later.

### Steps

1. Build a driver that accepts `lrcc -S -o out.s in.c`, `lrcc -c`, and `lrcc -o a.out`. Pass the resulting .o file to the system `cc` for linking.
2. Implement the common infrastructure for arena allocation, string interning, and diagnostics in the format “file:line:column: error: message”.
3. Write a temporary preprocessor that splices lines, removes comments, and splits the input into preprocessing tokens. Report preprocessing directives as unsupported.
4. Implement the lexical filter. From the outset, return each identifier as two tokens, NAME followed by TYPE or VARIABLE (Section 8.2 of the design document).
5. Copy the excerpt from Appendix A of the design document into src/parse/c23.y. Use the standard's grammar to add rules for expressions, statements, initializers, and attributes. Follow Section 8.4 of the design document to keep the grammar conflict-free. Build the AST only for function definitions, return statements, integer constants, and the four basic arithmetic operations. Have all other rules return a node indicating an unsupported construct.
6. Limit semantic analysis to the int type.
7. Limit the IR and code generator to constants, the four basic arithmetic operations, and ret. For now, put every value on the stack (Section 12.3 of the design document).
8. Add a test in tests/run/ that checks for exit status 42 and run it with `make test`.

### Completion criteria

- The following commands print 42.
  ```sh
  printf 'int main(void){return 6*7;}\n' > t.c
  ./build/lrcc -o t t.c && ./t; echo $?
  ```
- Lrama generates the parser with `%expect 0` in place.
- The test above passes in CI.

## Phase 2 – Parsing and the AST

The preprocessor is still incomplete. Use files preprocessed by GCC as input when testing the parser.

### Steps

1. Build the AST for every grammar rule. Represent a declaration as a sequence of declaration specifiers (DeclSpec) paired with a declarator. Defer type construction (Section 8.8 of the design document).
2. Implement `-fsyntax-only`, `-fdump-ast` (dump the AST as text), and `-x cpp-output` (accept preprocessed input).
3. Implement `--trace-ctx` to display name context operations. Use it to investigate misclassified type names.
4. Write a script to fetch Jourdan and Pottier's tests into tests/external/ and run them.
   ```sh
   git clone --depth 1 https://github.com/jhjourdan/C11parser tests/external/C11parser
   ```
   Expect files ending in `.fail.c` to produce syntax errors and all others to parse successfully, with two exceptions. In lrcc, atomic_parenthesis.c produces a syntax error because the parser treats `_Atomic` immediately followed by `(` as a type specifier. The parser accepts bitfield_declaration_ambiguity.fail.c because rejecting it requires semantic analysis.
5. Add C23 syntax tests under tests/parse/c23/. For each row in the table in Section 8.5 of the design document, include at least one example that parses and one that fails. Include these failure cases.
   ```c
   typedef int T;
   void f(void) { auto T = 1; }      /* Redeclaring a typedef name with type inference is a syntax error. */
   int h(int (T)) { T = 1; return 0; } /* (T) is an abstract declarator, so T in the body is a type name. */
   int k(a) int a; { return a; }     /* K&R-style definitions are a syntax error in C23. */
   ```
6. Build a corpus of real code. Preprocess glibc headers, Lua, and zlib with GCC, leaving `__GNUC__` undefined, then parse them with lrcc. Use macros to remove or replace `__attribute__` and `__typeof__` in GCC's own stddef.h.
   ```sh
   git clone --depth 1 https://github.com/lua/lua tests/external/lua
   git clone --depth 1 https://github.com/madler/zlib tests/external/zlib
   gcc-14 -E -std=c23 -U__GNUC__ -U__GNUC_MINOR__ -U__GNUC_PATCHLEVEL__ \
       '-D__attribute__(x)=' -D__typeof__=typeof \
       -Itests/external/lua -DLUA_USE_LINUX tests/external/lua/lapi.c > lapi.i
   ./build/lrcc -fsyntax-only -x cpp-output lapi.i
   ```
7. Add tests in tests/parse/ast/ that compare AST dumps with expected output.

### Completion criteria

- Lrama generates the parser with `%expect 0` in place.
- All 43 J&P tests give the results described in step 4.
- All C23 syntax tests give the expected results.
- The entire corpus parses successfully (about 40 glibc headers and all .c files in Lua and zlib).
- Tests check `-fdump-ast` against expected output.

## Phase 3 – Preprocessor

### Steps

1. Write the lexer for preprocessing tokens. Handle line splicing, comments, pp-numbers with digit separators, `::`, universal character names, and UTF-8 identifiers.
2. Implement preprocessing directives. Support `#include` (using the search order in Section 6.6 of the design document), `#include_next`, `#define`, `#undef`, the `#if` family (including `#elifdef` and `#elifndef`), `#line`, `#error`, `#warning`, `#pragma` (including `#pragma once`), `#embed`, and the null directive.
3. Implement macro expansion using hide sets. Handle `#`, `##`, `__VA_ARGS__`, and `__VA_OPT__`.
4. Evaluate `#if` expressions with a hand-written operator-precedence parser. Support `defined`, `__has_include`, `__has_embed`, `__has_c_attribute`, `__has_builtin`, `true`, and `false`.
5. Define the predefined macros as specified in Section 6.5 of the design document. Compare the target-specific macro values with the output of the following command.
   ```sh
   gcc-14 -dM -E -x c /dev/null | sort
   ```
6. Implement `-E` with line markers such as `# 1 "file"` and `-E -P` without markers.
7. Put the initial versions of the bundled headers (stddef.h, stdarg.h, stdbool.h, limits.h, and float.h) in include/.
8. Switch the Phase 2 corpus from GCC's preprocessor to lrcc's own preprocessor.

### Tests

- Add every example labeled EXAMPLE in the standard's preprocessing section to tests/pp/.
- Add tests for C23 preprocessing features (`#elifdef`, `#warning`, `#embed` and its parameters, `__VA_OPT__`, and `#if true`).
- Give lrcc and gcc-14 the same headers and compare their `-E -P` output as token sequences. Ignore whitespace differences.
  ```sh
  INC="-nostdinc -isystem include -isystem /usr/include/x86_64-linux-gnu -isystem /usr/include"
  gcc-14 -E -P -std=c23 -U__GNUC__ -U__GNUC_MINOR__ -U__GNUC_PATCHLEVEL__ $INC foo.c > gcc.i
  ./build/lrcc -E -P $INC foo.c > lrcc.i
  ruby tools/cmp_tokens.rb gcc.i lrcc.i
  ```

### Completion criteria

- All preprocessing examples from the standard and all C23 directive tests pass.
- Across the corpus, lrcc and gcc-14 produce identical token sequences with `-E -P`.
- lrcc can parse the Phase 2 corpus using its own preprocessor.

## Phase 4 – Semantic analysis and basic code generation

This is the longest phase. Implement types and declarations and get programs that use integers, pointers, arrays, and structs running correctly. Phase 5 covers floating point and passing structs by value.

### Steps

1. Implement the type representation and symbol table (Sections 9.1 and 9.2 of the design document).
2. Implement declarations for scalars, pointers, arrays, functions, structs, unions, and enums. Support typedef, `typeof`, `nullptr_t`, and `static_assert`.
3. Implement expressions, including integer promotions, the usual arithmetic conversions, implicit conversion nodes (ImplicitCast), pointer arithmetic, the conditional operator, `sizeof` and `alignof`, compound literals, and `_Generic`.
4. Implement constant expression evaluation with arbitrary-precision integers and compute struct layouts.
5. Implement statements and initializers, including designators, brace elision, empty initializers `{}`, and string initialization.
6. Implement IR generation. Allocate all local variables with alloca (Chapter 10 of the design document).
7. Extend x86-64 code generation to cover integer operations and comparisons, branches, switch, function calls (including the 7th and subsequent arguments), global variables, string literals, and PIE-compatible references (Section 12.4 of the design document). Add caller support for variadic functions so programs can call printf. For now, support only integer arguments and set al to 0.
8. Implement `-verify` mode and start recording the constraint paragraphs covered in this phase in spec/constraints.yml.
9. Write runtime tests in tests/run/. Use a macro to compare the expected value with the value of an expression (see “Write tests” under “Recurring tasks”).
10. Fetch c-testsuite into tests/external/, run it, and classify the failures.

### Completion criteria

- All tests in tests/run/ pass.
- Every c-testsuite failure is due to a feature planned for a later phase. No failures remain unexplained.
- `-verify` tests cover constraints on declarations, expressions, statements, and initializers.
- Programs that call `printf("%d\n", x)` run correctly.

## Phase 5 – ABI, floating point, and remaining types

In this phase, ensure that lrcc-generated code works correctly with code compiled by GCC, including libc.

### Steps

1. Implement float and double using SSE. Pay special attention to comparisons involving NaN (the parity flag set by ucomisd).
2. Implement passing and returning structs and unions by value using the psABI classes INTEGER, SSE, and MEMORY (Section 12.2 of the design document).
3. Implement callee support for variadic functions (`va_start`, `va_arg`, `va_copy`, and `va_end`). Include C23's single-argument `va_start` and functions with only `...` in the parameter list.
4. Implement long double (x87, via memory) and complex numbers.
5. Implement bit-fields.
6. Implement variable-length arrays. Diagnose jumps via `goto` or `switch` into the scope of an identifier with a variably modified type.
7. Implement thread-local storage and `-fPIC`.
8. Implement atomic operations on 1, 2, 4, and 8 bytes. Call libatomic for other sizes.
9. Implement `_BitInt(N)` for widths up to 64 bits.
10. Write an ABI test generator (tools/gen_abi_tests.rb) and add it to CI. See “Run ABI tests” under “Recurring tasks”.
11. Fetch gcc.c-torture/execute from the GCC source tree, run the tests, and classify the failures.

### Completion criteria

- The ABI tests (for example, 1,000 function pairs) yield identical results for all four combinations of lrcc and gcc-14.
- Every gcc.c-torture/execute failure is due to an unsupported extension or a feature planned for a later phase.
- Floating-point tests pass for NaN, infinity, -0.0, and printing long double values with printf.

## Phase 6 – Self-hosting

### Steps

1. Try compiling the lrcc sources with lrcc. With `__GNUC__` undefined, the glibc headers require only standard C (Section 14.1 of the design document). Compile both generated sources, parser.c and expr.c, with lrcc as well.
2. Add a three-stage build to the Makefile.
   ```make
   bootstrap:
   	$(MAKE) BUILD=build/stage1 CC=gcc-14
   	$(MAKE) BUILD=build/stage2 CC=$(abspath build/stage1/lrcc)
   	$(MAKE) BUILD=build/stage3 CC=$(abspath build/stage2/lrcc)
   	ruby tools/compare_stages.rb build/stage2 build/stage3
   ```
   Have tools/compare_stages.rb compile every lrcc source file to assembly with both stage2 and stage3, then compare the outputs byte for byte.
3. If the outputs differ, check these causes in order. Does the output depend on hash table iteration order or pointer values? Does lrcc read uninitialized memory (build stage1 with AddressSanitizer to check)? Does lrcc miscompile its own sources (follow “Reduce a failing program” to minimize the example)?

### Completion criteria

- `make bootstrap` produces identical assembly from stage2 and stage3.
- All tests pass with the stage2 build of lrcc.

## Phase 7 – Finish C23 features

Copy the table from Appendix B of the design document into spec/features.yml. Complete the P7 rows one at a time, following “Implement a C23 feature” under “Recurring tasks”.

This phase covers the following major features.

- Type inference with `auto` and support for `constexpr`
- All widths of `_BitInt` (use the runtime for arithmetic above 128 bits)
- Underlying types for enums and enumeration constants outside the range of int
- Semantics of standard attributes
- Compound literals with storage classes and improved tag compatibility
- Identifiers based on UAX #31
- stdbit.h, stdckdint.h, and `__STDC_VERSION_*_H__` in each header
- Remaining work on atomic types

Fetch and run the C23 tests from GCC and Clang (gcc.dg/c23-*.c and clang/test/C/C23). Their annotations differ from those used by lrcc's `-verify`. Either write a conversion script (tools/dg2verify.rb) or compare only whether compilation succeeds or fails.

### Completion criteria

- All rows through P7 in spec/features.yml are complete, with deferred items (decimal floating point and FENV_ROUND) explicitly assigned to P10.
- The GCC and Clang C23 tests for the features in scope give the expected results.

## Phase 8 – Real-world projects and GNU extensions

### Steps

1. List the target projects in spec/projects.yml. Start with Lua, zlib, and SQLite. Add others as needed.
2. Build Lua and run the official test suite.
3. Build zlib and run its bundled tests.
   ```sh
   CC=/path/to/lrcc ./configure && make && make test
   ```
4. Build the sqlite3 shell from the SQLite amalgamation and check its behavior with SQL scripts. If possible, also build testfixture and run the tests.
5. As projects require GNU extensions, implement them in the order given in Section 14.4 of the design document. Enable them only with `-std=gnu23`. Record the required extensions in spec/projects.yml.

### Completion criteria

- Every project listed in spec/projects.yml builds and passes its tests.
- The required GNU extensions and their support status are documented.

## Phase 9 – Optimization

### Steps

1. Set up differential testing first (see “Run differential tests” under “Recurring tasks”).
2. Add passes in this order. Start with mem2reg, followed by constant propagation and folding, copy propagation and dead code elimination, control flow simplification, linear scan register allocation, and peephole optimization. After each addition, check all three conditions below.
   - The IR verifier reports no errors after the pass.
   - Tests that use `-fdump-ir` to compare the IR before and after the pass succeed.
   - Differential tests find no mismatches.
3. Improve performance when `#embed` supplies large amounts of initializer data (Section 6.4 of the design document).

### Completion criteria

- All 10,000 differential tests comparing lrcc at `-O1` with gcc-14 at `-O0` produce matching results.
- Compilation time and memory use for the SQLite amalgamation meet the targets in Chapter 18 of the design document.

## Phase 10 – Complete conformance work and release

### Steps

1. Complete spec/constraints.yml by extracting every paragraph under “Constraints” in N3220. Write a Ruby script to convert the PDF to text and find the headings, then review the resulting draft by hand.
2. Run `ruby tools/conformance.rb` to list paragraphs missing a diagnostic or test. Fill in the gaps until the count reaches 0.
3. Document implementation-defined behavior in docs/impl-defined.md, following the order of Annex J.3.
4. Finalize the values of the conditional feature macros (Section 2.2 of the design document).
5. Implement `#pragma STDC FENV_ROUND` and `FENV_DEC_ROUND` or document why you chose to omit them.
6. Verify how `-std=c17` and `-std=c11` affect keywords and the meaning of `()`.
7. Create a distribution tarball with `make dist`. Include parser.c, parser.h, and expr.c from build/gen/ so users can build lrcc without Ruby.
8. Tag the version and publish the release.
9. Optionally, start work on decimal floating point.

### Completion criteria

- `ruby tools/conformance.rb` reports 0 uncovered paragraphs.
- docs/impl-defined.md exists.
- You can unpack the tarball produced by `make dist`, build lrcc, and pass all tests on a system without Ruby.

## Recurring tasks

### Change the grammar

1. Write tests first. Include examples that should parse successfully and examples that should fail.
2. Edit src/parse/c23.y. Mark empty rules with `%empty` and avoid string aliases for tokens in rules.
3. Run `make parser`. If it reports conflicts, inspect build/gen/parser.output using the “Troubleshooting” table.
4. Run the syntax tests (J&P tests, C23 syntax tests, and the corpus).
5. Commit the changes.

### Implement a C23 feature

1. Mark the row in spec/features.yml as “in progress”.
2. Read the relevant section of N3220 and record the constraint paragraphs in spec/constraints.yml.
3. Write `-verify` tests to check diagnostics for constraint violations and runtime tests to check semantics.
4. Implement the feature.
5. Mark the row in spec/features.yml as “complete”.

### Write tests

Run semantic analysis tests (tests/sema/) with `lrcc -fsyntax-only -verify`. Specify expected diagnostics in comments.

```c
constexpr float f = 0.1;   // expected-error {{not exactly representable}}
constexpr float g = 0.5;   // No diagnostic because float can represent 0.5 exactly.
```

In runtime tests (tests/run/), use a macro to compare the expected value with the value of an expression. Exit with a failure status if they differ.

```c
/* tests/run/test.h */
#include <stdio.h>
#include <stdlib.h>
#define ASSERT(want, got)                                                  \
    do {                                                                   \
        long long w_ = (want), g_ = (got);                                 \
        if (w_ != g_) {                                                    \
            printf("%s:%d: %s => %lld, want %lld\n",                       \
                   __FILE__, __LINE__, #got, g_, w_);                      \
            exit(1);                                                       \
        }                                                                  \
    } while (0)
```

```c
/* tests/run/arith.c */
#include "test.h"
int main(void) {
    ASSERT(42, 6 * 7);
    ASSERT(-1, (signed char)255);
    ASSERT(8, sizeof(long));
    return 0;
}
```

### Run ABI tests

1. Generate the caller and callee files.
   ```sh
   ruby tools/gen_abi_tests.rb --seed 1 --count 1000 --out build/abi
   ```
2. Compile the caller and callee with all four combinations of lrcc and gcc-14. Link and run each combination, then compare the outputs. Automate these steps in the abi mode of tools/run_tests.rb.
3. If the outputs differ, reduce the function type to the smallest case that reproduces the issue. Save the test in tests/abi/ before fixing the bug.

### Run differential tests

```sh
csmith --seed "$SEED" > t.c
gcc-14 -O0 -w -I"$CSMITH_INC" t.c -o ref && ./ref > ref.out
./build/lrcc -O1 -I"$CSMITH_INC" t.c -o out && ./out > out.out
cmp ref.out out.out
```

Set CSMITH_INC to the directory containing Csmith's bundled header (csmith.h). If the outputs differ, proceed to “Reduce a failing program” below.

### Reduce a failing program

Give C-Vise a script that uses its exit status to indicate whether the test case is still interesting. Undefined behavior introduced during reduction would invalidate the comparison, so require Clang's sanitizers to report no problems as well.

```sh
#!/bin/sh
# interesting.sh returns 0 if lrcc and gcc-14 produce different output and no undefined behavior is detected.
clang -O0 -w -fsanitize=undefined,address -fno-sanitize-recover=all t.c -o san \
    && ./san > /dev/null 2>&1 || exit 1
gcc-14 -O0 -w t.c -o ref && ./ref > ref.out 2>&1 || exit 1
/path/to/lrcc -O1 t.c -o out 2>/dev/null && ./out > out.out 2>&1 || exit 1
! cmp -s ref.out out.out
```

```sh
chmod +x interesting.sh
cvise ./interesting.sh t.c
```

### Upgrade Lrama

1. Run `make grammar-check` and save the current snapshots with `cp -R build/grammar build/grammar-before`.
2. Review Lrama’s NEWS.md and run `bundle update lrama`. Check the new revision in Gemfile.lock.
3. Run `make parser grammar-check`. Review the expanded grammars, the generated C code, and the state reports. Compare the snapshots with the following commands.
   ```sh
   bundle exec lrama diff build/grammar-before/c23.json build/grammar/c23.json
   bundle exec lrama diff build/grammar-before/expr.json build/grammar/expr.json
   ```
4. Run `make test conformance bootstrap` before committing the lockfile.

## Troubleshooting

| Symptom | Solution |
|---|---|
| `make parser` fails with “shift/reduce conflicts: N found, 0 expected” | Find the state in the “State N conflicts” list at the top of build/gen/parser.output. Read the “Conflict on X” line and check which state supplied the lookahead. Often, only one alternative has an empty rule (an optional part) before NAME. Split the alternatives according to whether attributes are present, for example, or use `ioption`. |
| Lrama reports “reduce/reduce conflicts” | `%expect` allows no reduce/reduce conflicts. Rewrite the grammar to distinguish the alternatives explicitly and avoid relying on rule order. See the parameter declarator example in Section 8.4 of the design document. |
| Lrama stops with “undefined method 'first_line' for nil” | A rule uses a string alias such as `"->"`. Replace it with the token name (for example, PTR). |
| Lrama stops with “invalid byte sequence in US-ASCII” | The grammar file contains non-ASCII characters. Run Lrama with `LANG=C.UTF-8`. |
| Lrama reports “parse error” on a line containing `%{` or `%code` | Lrama does not support unqualified `%code { }`. Put `%{ %}` at the start of the declarations section. |
| `-W` warns “empty rule without %empty” | Mark the empty rule with `%empty`. |
| Lrama stops with NoMethodError when using `-r counterexamples` | This appears to be a bug in 0.8.0. Inspect the `-r states,solved` report. |
| Lrama exits successfully despite conflicts | Restore the missing `%expect 0` in the grammar file. |
| The build continues with a stale parser.c after a conflict causes generation to fail | Restore the missing `.DELETE_ON_ERROR:` in the Makefile. |
| Compiling parser.c fails with “build/gen/parser.h: No such file or directory” | The generated parser.c uses the exact path passed to `--header`. Compile from the repository root with `-I.`. |
| The parser treats a type name as a variable or vice versa, as in “syntax error, unexpected VARIABLE, expecting TYPE” | Use `--trace-ctx` to display name context operations. Check that pushes and pops match, when each declarator is registered, and how parameters are replayed in function definitions. |
| A parameter is invisible in the body of a function with a parenthesized name, such as `int (f)(int T) {...}` | The parser changes the declarator kind to “other” just because of the parentheses. Preserve the original kind (Section 8.3 of the design document). |
| glibc's tgmath.h reports “Unsupported compiler; you cannot use <tgmath.h>” | Check that the search order finds the bundled tgmath.h before reaching libc's include directory. |
| glibc's stdbit.h reports undefined built-in functions | Check whether `__has_builtin` returns 1 for unimplemented built-ins. |
| Declarations of `_Float32` and similar names cause syntax errors in glibc headers | The parser treats `_Float32` and similar names as keywords. Restore their status as ordinary identifiers (Section 14.3 of the design document). |
| ld warns about making the stack executable | Emit `.section .note.GNU-stack,"",@progbits` at the end of the assembly. |
| printf receives incorrect floating-point argument values | For variadic calls, check that al holds the number of vector registers used and that the stack is aligned to 16 bytes at the call site. |
| A function returns a corrupted struct | Compare psABI classifications with GCC using the ABI tests. Return structs larger than 16 bytes via a hidden pointer. |
| stage2 and stage3 produce different output during self-hosting | Follow the checks in Phase 6, step 3, in order. |

## Glossary

| Term | Meaning |
|---|---|
| LALR(1) | An LR parsing method with one token of lookahead. The default in Lrama and Bison. |
| IELR(1) | A method that selectively splits states to avoid conflicts caused by merging states in LALR(1). Lrama offers experimental support via `%define lr.type ielr`. |
| Shift/reduce and reduce/reduce conflicts | Two actions occupy the same entry in the parse table. Keep the conflict count at 0 in the lrcc grammar. |
| Empty rule | A rule that can reduce without consuming input. Write `%empty` in Lrama. |
| J&P method | The method described in Jourdan and Pottier's paper. Pass each identifier as two tokens, NAME followed by TYPE or VARIABLE, and manage the name context in the grammar's semantic actions. |
| Name context | Scope information the parser maintains solely to determine whether an identifier is a typedef name. |
| Lexical filter | The layer that converts preprocessing tokens into parser tokens (the implementation of yylex). |
| Semantic action | C code that runs when the parser reduces a rule (the `{ ... }` block). |
| psABI | Processor-specific ABI conventions. On x86-64, these follow the System V AMD64 psABI. |
| PIE | Position-independent executable. This is the default on Ubuntu. |
| Self-hosting | A compiler's ability to compile its own source code. |
| Differential testing | Compiling the same program with two compilers and comparing the results of running the executables. |
| Conformance matrix | Tables in spec/ that map clauses and features of the standard to diagnostics and tests. |

## Where to look when in doubt

| Question | Reference |
|---|---|
| How to interpret the standard | N3220. If it leaves a question open, consult the WG14 issue list and the GCC and Clang tests. |
| How Lrama behaves | Lrama's NEWS.md and the source files in the gem (lib/lrama/ and template/bison/yacc.c) |
| Calling convention and data layout | x86-64 psABI |
| How existing compilers behave | Output from gcc-14 and clang (`-S`, `-E`, `-dM`) |
| Why the design takes this approach | The design document (design.md) |

Last updated December 20, 2026

