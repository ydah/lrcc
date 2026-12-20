# lrcc

lrcc is a C compiler for x86-64 that implements a subset of C23.
It is written in C17 and uses [Lrama](https://github.com/ruby/lrama) to generate the parser.
lrcc handles preprocessing through assembly generation and invokes the system `cc` to assemble and link the output.

## Build and run

The primary target is x86-64 Linux with glibc.
Building from source requires a C17 compiler, Make, ar, Git, Ruby, and Bundler.
On Linux, lrcc links against libatomic.
The Linux tests assume GCC 14.

```sh
bundle install
make -j4
./build/lrcc tests/run/return.c -o build/example
./build/example
echo $?
```

The last command should print `42`.
If you move `build/lrcc`, copy `build/include` and `build/liblrcc.a` alongside it.

Since the [implementation guide](docs/procedure.md) was written, the project has switched to the `master` branch of Lrama on GitHub.
Regular builds use the commit pinned in [Gemfile.lock](Gemfile.lock).
To pick up changes from `master`, run `bundle update lrama` followed by `make test`.

The `build/lrcc.tar.gz` archive produced by `make dist` includes the generated parser.
You can unpack the archive and run `make` without Ruby.
Running the tests requires Ruby.

## Inspect compilation stages

```sh
./build/lrcc -E -P tests/run/macro.c
./build/lrcc -fdump-ast tests/run/return.c
./build/lrcc -O1 -fdump-ir tests/run/return.c
./build/lrcc -S -g tests/run/return.c -o build/return.s
./build/lrcc -c tests/run/return.c -o build/return.o
```

`-fsyntax-only` stops after parsing.
Use `-S -o /dev/null` to check semantic diagnostics as well.
`-verify` matches diagnostics against source annotations such as `expected-error`.

## Tests

| Command | What it checks |
| --- | --- |
| `make test` | Program results, diagnostics, syntax trees, preprocessing, the driver, and calling conventions |
| `make bootstrap` | Build lrcc twice with itself, compare the stage 2 and stage 3 output, then run the regular tests with stage 2 |
| `make differential` | Compare lrcc at `-O1` with GCC at `-O0` on 10,000 unsigned integer expressions |
| `make corpus` | Run the Jourdan and Pottier parser tests and preprocess and parse glibc headers, Lua, and zlib |
| `make projects` | Test sorting and arithmetic in Lua, compression and decompression in zlib, and SQL execution in SQLite |
| `make sqlite` | Build the SQLite 3.50.4 library and shell, run the [SQL script](tests/projects/sqlite.sql), and compare its output with the [expected results](tests/projects/sqlite.txt) |
| `make conformance` | Compile valid examples, match diagnostics, and run executable tests from the [N3220 constraint inventory](spec/constraints.yml) |
| `make c23` | Check acceptance, diagnostic locations and messages, and selected runtime results for [C23 tests from GCC and Clang](spec/c23.yml) |

The first run downloads external tests and project sources into `tests/external`.
`make c23` and `make sqlite` require curl.
Extracting SQLite also requires unzip.
The SQLite build uses `-std=gnu23` with threading and dynamic extension loading disabled.
The resulting shell is `build/projects/sqlite/sqlite3`.

Set `REF_CC` to choose the reference compiler, `SEED` to change the random seed, and `COUNT` to change the expression count.
For more detailed ABI tests, use the following commands to vary the compilers that build the caller and callee.

```sh
ruby tools/run_tests.rb abi build/lrcc --count 1000 --out build/abi-int
ruby tools/run_tests.rb abi build/lrcc --float --count 1000 --out build/abi-float
```

On macOS, lrcc produces x86-64 Mach-O binaries.
Running them on Apple Silicon requires Rosetta.
On macOS, `make bootstrap` and `make projects` use Clang to preprocess sources that depend on the macOS SDK and lrcc to compile them.
To generate Linux assembly on macOS, pass `--target=x86_64-linux-gnu -S` and specify the search paths for the required Linux headers.

## Conformance checks

Of the 159 constraint paragraphs in [N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf), 149 have both a valid example and a diagnostic test.
Four paragraphs on conditional support for atomic types and on `#embed` have only runtime tests.
Six paragraphs on decimal floating point have no tests yet.
`ruby tools/conformance.rb --strict` exits with status 1 if any paragraph lacks a valid example or a diagnostic test.
Each paragraph has representative tests that cover only some of the requirements in the standard.

To check the paragraph numbers against the original text, obtain the N3220 PDF and run the following commands.

```sh
pdftotext -layout n3220.pdf build/n3220.txt
ruby tools/extract_constraints.rb build/n3220.txt
```

## Implementation status

lrcc generates code for integers, pointers, structures, bit-fields, variable length arrays, variadic arguments, atomic operations, `float`, and `double`, among other features.
The maximum width of `_BitInt` is 4096 bits.
Operations on values 65 bits or wider use the bundled runtime.
At `-O1`, lrcc folds integer constants and removes unused constants.

Features in the [design document](docs/design.md) that remain unsupported include definitions and uses of thread-local variables, complex numbers, and `long double` arithmetic.
`-std=gnu23` permits extra semicolons at file scope and changes which system headers are selected.
Support for GNU extensions is limited.
Some errors go undiagnosed, and unsupported code can produce incorrect results.
See the [feature list](spec/features.yml), [implementation-defined behavior](docs/impl-defined.md), and [external project test coverage](spec/projects.yml) for details.
