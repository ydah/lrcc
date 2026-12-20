require "open3"
require "tmpdir"

compiler = File.expand_path(ARGV.fetch(0))
Dir.mktmpdir do |dir|
  path = File.join(dir, "input.c")
  pp = lambda do |input, *opts, bad: nil, markers: false|
    File.binwrite(path, input)
    args = [compiler, "-E", *("-P" unless markers), *opts, path]
    out, err, status = Open3.capture3(*args)
    if bad
      abort "expected #{bad.inspect}, got #{err.inspect}" unless status.exitstatus == 1 && err.match?(bad)
    else
      abort "#{input}\n#{err}" unless status.success?
    end
    out.strip
  end
  check = lambda do |want, input, *opts|
    got = pp.call(input, *opts)
    abort "#{input}\nexpected #{want.inspect}, got #{got.inspect}" unless got == want
  end

  check.call("int x;\nint y;", "i\\\nnt/**/x; // hidden\\\n also hidden\nint y;")
  trigraphs = %q{"??= ??/ ??! ??( ??) ??< ??> ??- ??'"}
  check.call(trigraphs, trigraphs)
  check.call("??=define N 42\nN", "??=define N 42\nN")
  check.call(%q{u8"/* hi */" 1'000 0x1p-2 a::b}, %q{u8"/* hi */" 1'000 0x1p-2 a::b})
  check.call("int value;", "# 42 \"src.c\" 2\nint value;", "-x", "cpp-output")
  pp.call("int a;\n /* broken", bad: /:2:2: error: .*comment/)
  pp.call("\"missing", bad: /:1:1: error: .*literal/)

  check.call("42", "#define X 42\nX")
  check.call("1 + 2 + 3", <<~C)
    #define X(x,y) x + y
    #define F X
    F(1, X(2, 3))
  C
  check.call('42 "X + 1" "42"', <<~C)
    #define X 42
    #define STR(x) #x
    #define ID(x) STR(x)
    #define CAT(x,y) x ## y
    CAT(4,2) STR( X  +/**/ 1 ) ID(X)
  C
  check.call("x\nx , y , z", <<~C)
    #define ADD(x,...) x __VA_OPT__(, __VA_ARGS__)
    ADD(x)
    ADD(x, y , z)
  C
  check.call("a b f(3)", <<~C)
    #define a b
    #define b a
    #define f(x) f(x)
    a b f(3)
  C
  check.call("42 OFF", "V OFF", "-DV=42", "-DOFF", "-UOFF")
  pp.call("#define BAD(a,b) a ## b\nBAD(+,*)", bad: /paste/)
  pp.call("#define F(a) a\nF(1,2)", bad: /argument/)

  check.call("ok", <<~C)
    #define A 0b1'010
    #if false
    #error ignore
    #elifdef NO
    no
    #elifndef A
    no
    #elif defined A && (A * 2 + 1 == 21) && true && !defined(__GNUC__)
    #if (-1 < 1U || 1 ? 0 : 1 / 0) || (0 && 2 / 0)
    no
    #else
    ok
    #endif
    #endif
  C
  check.call("matched", <<~C)
    #if 'A' == 65 && -1 < 0 && (-1 > 0u) && !UNKNOWN && !__has_builtin(fake)
    #if __has_c_attribute(nodiscard) && defined(__has_include) && __STDC_VERSION__ == 202311L
    matched
    #endif
    #endif
  C
  check.call('42 "new.c"', "#line 42 \"new.c\"\n__LINE__ __FILE__")
  pp.call("#if 1\n", bad: /unterminated/)
  pp.call("#elifndef X", bad: /without/)
  pp.call("#if 1/0\n#endif", bad: /zero/)
  check.call("ok", <<~C)
    #if 2 + 3 * 4 == 14 && (1 << 2 + 1) == 8 && 12 / 3 / 2 == 2 && 5 % 3 == 2
    #if (7 ^ 3 & 1 | 8) == 14 && ~0U >> 63 == 1 && -2 >> 1U == -1
    #if (1 ? -1 : 0U) > 0 && (0 ? 1 : 0 ? 2 : 3) == 3
    #if 0 && (1 ? 1/0 : 2) || (1 || (0 && 1/0) || 1/0) && (0 ? 1 << 64 : 1)
    ok
    #endif
    #endif
    #endif
    #endif
  C
  pp.call("#if (1 || 1/0) && 2/0\n#endif", bad: /:1:20: error: division by zero/)
  pp.call("#if 0 ? 1 : 2 << 64\n#endif", bad: /invalid shift count/)
  pp.call("#if 1 || (2 + )\n#endif", bad: /:1:15: error: .*syntax error/)
  pp.call("#if 1 ? 2\n#endif", bad: /syntax error, unexpected end of file/)
  check.call("deep", "#if #{'(' * 600}1#{')' * 600}\ndeep\n#endif")
  pp.call("#error not here", bad: /not here/)

  File.write(File.join(dir, "once.h"), "#pragma once\n#define ANSWER 42\nonce\n")
  File.write(File.join(dir, "lib.h"), "#include_next <lib.h>\n")
  Dir.mkdir(File.join(dir, "other"))
  File.write(File.join(dir, "other/lib.h"), "other\n")
  check.call("once\nother\n42", <<~C, "-I#{dir}", "-I#{dir}/other")
    #define H "once.h"
    #if __has_include(H) && !__has_include("not-here.h")
    #include H
    #include "once.h"
    #include <lib.h>
    ANSWER
    #endif
  C
  File.binwrite(File.join(dir, "data"), "\x00\xFF\x01")
  File.binwrite(File.join(dir, "empty"), "")
  embedded = <<~C
    #define RES "data"
    #define ADD(x) x,
    int data[] = {
    #embed RES prefix(ADD(42)) suffix(, 11)
    };
    int next[] = {
    #embed RES limit(1)
    };
  C
  check.call("int data[] = {\n42,0,255,1, 11\n};\nint next[] = {\n0\n};", embedded)
  ast, err, status = Open3.capture3(compiler, "-fdump-ast", path)
  abort "unexpected embedded data: #{ast}\n#{err}" unless status.success? &&
      ast.scan(/\(number (\d+)\)/).flatten == %w[42 0 255 1 11 0]
  File.write(path, "[[custom(\n#embed \"data\"\n)]] int a;\n")
  ast, err, status = Open3.capture3(compiler, "-fdump-ast", path)
  abort "lost attribute data: #{ast}\n#{err}" unless status.success? && ast.include?("0,255,1")
  bytes = (0..255).to_a.pack("C*") * 256
  File.binwrite(File.join(dir, "blob"), bytes)
  check.call(bytes.bytes.join(","), '#embed "blob"')
  check.call("0,1", '#embed "blob" limit(2)')

  check.call("1,0,255,3\n42\n42", <<~C)
    #if __has_embed("data") == __STDC_EMBED_FOUND__ && __has_embed("empty") == __STDC_EMBED_EMPTY__
    #embed "data" limit(1+1) prefix(1,) suffix(,3)
    #embed "empty" if_empty(42)
    #embed "data" limit(0) if_empty(42)
    #endif
  C
  check.call("yes", "#if !__has_embed(\"data\" unknown(1))\nyes\n#endif")
  pp.call('#if __has_embed("data" limit(defined(X)))' + "\n#endif", bad: /defined in embed limit/)
  pp.call('#if __has_c_attribute(123)' + "\n#endif", bad: /expected attribute token/)
  pp.call("#embed \"data\" vendor::custom(1)", bad: /unsupported/)
  pp.call("#include \"not-here.h\"", bad: /not-here.h/)

  header = pp.call(<<~C)
    #define __need_size_t
    #include <stddef.h>
    #ifdef __need_size_t
    #error leaked partial include
    #endif
    #include <stddef.h>
    #include <stdarg.h>
    #include <stdbool.h>
    #include <limits.h>
    #include <float.h>
    #if INT_MAX != 2147483647 || LONG_WIDTH != 64 || DBL_MANT_DIG != 53
    #error unexpected target
    #endif
    #if __STDC_VERSION_STDDEF_H__ != 202311L || !__bool_true_false_are_defined
    #error missing macros
    #endif
    va_start(ap)
  C
  abort header unless header.include?("size_t") && header.include?("nullptr_t") &&
                      header.include?("__builtin_va_start(ap)")

  check.call("other", "#define lib bad\n#include <lib.h>", "-I#{dir}", "-I#{dir}/other")
  check.call("x y", "#define DECL(name, fields...) name fields\nDECL(x, y)")
  check.call("x + +1", "#define P +\nx P+1")
  check.call("P + 1", "%:define M(x) x %:%: 1\nP + M()")
  check.call("yes", "#define lib bad\n#if __has_include(<lib.h>)\nyes\n#endif", "-I#{dir}")

  check.call("1", "__STRICT_ANSI__")
  check.call("42", "#define π 42\n\\u03c0")
  check.call("42", "#define X _Pragma(\"STDC FP_CONTRACT OFF\")\nX 42")
  check.call('"" "A+A"', <<~C)
    #define MASK(x, ...) #__VA_OPT__(x+x)
    MASK(A) MASK(A,1)
  C
  check.call("a b", <<~C)
    #define KEEP(x, ...) __VA_OPT__(a x ## x) ## b
    KEEP(, value)
  C
  pp.call("#define F(x) #y", bad: /parameter/)
  pp.call("#define F(...) __VA_OPT__(##x)", bad: /paste/)
  pp.call("#define F(...) __VA_OPT__(__VA_OPT__(x))", bad: /nested/)
  pp.call("#define F(...) __VA_OPT__(x", bad: /unterminated/)
  pp.call("#if 0\n#else\n#else\n#endif", bad: /after/)
end

Dir.mktmpdir("embed-", File.dirname(compiler)) do |dir|
  source = File.join(dir, "blob.c")
  bytes = (0..255).to_a.pack("C*") * 32
  File.binwrite(File.join(dir, "blob"), bytes)
  File.write(source, <<~C)
    unsigned char global[] = {
    #embed "blob"
    };
    int integers[] = {
    #embed "blob" limit(3)
    };
    int main(void) {
      unsigned char local[8200] = {
      #embed "blob"
      };
      if (sizeof global != 8192 || sizeof integers != 3 * sizeof(int)) return 1;
      if (local[8199] || integers[2] != 2) return 2;
      for (int i=0; i<8192; i++)
        if (global[i] != (i & 255) || local[i] != global[i]) return 3;
      return 0;
    }
  C
  asm, err, status = Open3.capture3(compiler, "-S", source, "-o", "-")
  abort err unless status.success?
  abort "embedded data expanded per byte" if asm.lines.size > 2048
  exe = File.join(dir, "check")
  system(compiler, "-O1", source, "-o", exe, exception: true)
  system(exe, exception: true)
  File.write(source, "char a[2] = {\n#embed \"blob\"\n};\n")
  _, err, status = Open3.capture3(compiler, "-S", source, "-o", "-")
  abort "expected excess initializer" if status.success? || !err.include?("excess initializer")
end
