require "open3"
require "tmpdir"

compiler = File.expand_path(ARGV.fetch(0))
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    compile = lambda do |std, source, reject: false, level: "-O0"|
      File.write("input.c", source + "\n")
      args = reject ? %w[-S -o /dev/null] : %w[-o program]
      _, err, status = Open3.capture3(compiler, "-std=#{std}", level, *args, "input.c")
      if reject
        abort "#{std} accepted or crashed on #{source}: #{err}" unless status.exitstatus == 1
      else
        abort "#{std} rejected #{source}: #{err}" unless status.success?
        _, err, status = Open3.capture3("./program")
        abort "#{std} expected 42, got #{status}: #{err}" unless status.exitstatus == 42
      end
    end

    {"c11" => 201112, "c17" => 201710}.each do |std, version|
      %w[-O0 -O1].each do |level|
        compile.call(std, <<~C, level: level)
          int f(a, b) float a; unsigned char b; { return a == 21 && b == 21 ? a + b : 0; }
          int main(void) { return f(21.0f, 277); }
        C
      end
      compile.call(std, <<~C)
        ??=if __STDC_VERSION__ != #{version}L || true || defined(__STDC_EMBED_FOUND__)
        #error wrong preprocessor mode
        #endif
        int true, false, bool, nullptr, typeof, typeof_unqual, static_assert, alignas, alignof;
        int constexpr, thread_local, _BitInt;
        #include <stddef.h>
        #include <stdbool.h>
        #include <stdalign.h>
        #include <stdatomic.h>
        #include <stdarg.h>
        #include <complex.h>
        #ifdef __STDC_VERSION_COMPLEX_H__
        #error unexpected C23 complex header version
        #endif
        #if !true || !__alignas_is_defined || defined(__STDC_VERSION_STDDEF_H__)
        #error wrong headers
        #endif
        _Static_assert(alignof(int) == 4, "ABI");
        int plus();
        int main(void) {
          auto int n = 40;
          alignas(8) bool b = true;
          return plus(n,b,1.0f);
        }
        int plus(a,b,c) float c; int a; char b; { return a + b + c; }
      C
      ["int x = 0b11;", "int x = 1'000;", "_Static_assert(1);", "int f(...);",
       "int a[3] = {};", "[[maybe_unused]] int x;", "enum e : int { a };",
       "int f(void) { auto x = 42; return x; }", "int f(void) { done: }",
       "int f(void) { label: int n; }", "int f(int) { return 0; }",
       "enum E { BIG = 4294967295u };", "struct S{int x;}; struct S{int x;};",
       "int f(x,y) int x; {return x;}", "int f(); int f(float);", "int f(void); int g(void){return f(1);}",
       "#define F(x,...) x\nint i = F(3);"].each do |source|
        compile.call(std, source, reject: true)
      end
    end
    compile.call("c23", "int f(); int main(void) {return f(42);}", reject: true)
    compile.call("c23", "int f(x) int x; {return x;}", reject: true)
  end
end
