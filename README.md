# lrcc

lrcc is a C compiler for x86-64 that implements a subset of C23.
It is written in C17 and uses [Lrama](https://github.com/ruby/lrama) to generate the parser.
lrcc handles preprocessing through assembly generation and invokes the system `cc` to assemble and link the output.

## Build and run

The primary target is x86-64 Linux with glibc.
Building from source requires a C17 compiler, Make, Git, Ruby, and Bundler.
The Linux tests assume GCC 14.

```sh
bundle install
make -j4
./build/lrcc tests/run/return.c -o build/example
./build/example
echo $?
```

The last command should print `42`.
If you move the executable, copy `build/include` alongside it.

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
| `make projects` | Test sorting and arithmetic in Lua and compression and decompression in zlib |
| `ruby tools/conformance.rb` | Check that the tests referenced by the [feature list](spec/features.yml) and [constraint inventory](spec/constraints.yml) exist |

`make corpus` and `make projects` fetch missing sources from GitHub into `tests/external`.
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

## Implementation status

Of the features in the [design document](docs/design.md), lrcc generates code for integers, pointers, structures, variadic arguments, `float`, and `double`, among others.
`_BitInt` supports widths up to 64 bits.
At `-O1`, lrcc folds integer constants and removes unused constants.

Bit-fields, variable length arrays, atomic operations, thread-local storage, complex numbers, and `long double` arithmetic are unsupported.
Some errors go undiagnosed, and unsupported code can produce incorrect results.
The [implementation-defined behavior document](docs/impl-defined.md) and the inventory of standard constraints are works in progress.
[External project tests](spec/projects.yml) cover selected parts of Lua and zlib.
