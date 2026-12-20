require "open3"
require "tmpdir"

compiler = File.expand_path(ARGV.fetch(0))
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    compile = lambda do |std, source, reject: false|
      File.write("input.c", source + "\n")
      args = reject ? %w[-S -o /dev/null] : %w[-o program]
      (reject ? %w[-O0] : %w[-O0 -O1]).each do |level|
        _, err, status = Open3.capture3(compiler, "-std=#{std}", level, *args, "input.c")
        if reject
          abort "#{std} accepted or crashed on #{source}: #{err}" unless status.exitstatus == 1
        else
          abort "#{std} rejected #{source}: #{err}" unless status.success?
          _, err, status = Open3.capture3("./program")
          abort "#{std} #{level} expected 42, got #{status}: #{err}" unless status.exitstatus == 42
        end
      end
    end

    {"c11" => 201112, "c17" => 201710}.each do |std, version|
      compile.call(std, <<~C)
        int f(a, b) float a; unsigned char b; { return a == 21 && b == 21 ? a + b : 0; }
        int main(void) { return f(21.0f, 277); }
      C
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
    out, err, status = Open3.capture3(compiler, "-std=gnu23", "--target=x86_64-linux-gnu",
                                      "-E", "-P", "-", stdin_data: "__USER_LABEL_PREFIX__ name\n")
    abort "incorrect ELF label prefix: #{out} #{err}" unless status.success? && out.strip == "name"
    compile.call("gnu23", <<~C)
      #if defined(__STRICT_ANSI__) || !defined(__GNUC__) || __SIZEOF_INT128__ != 16
      #error missing GNU mode
      #endif
      #include <limits.h>
      typedef int word __attribute__((__mode__(__word__)));
      static_assert(sizeof(word) == 8 && LLONG_MAX > INT_MAX);
      __extension__ typedef unsigned __int128 wide;
      struct __attribute__((__packed__)) P { char tag; int value; };
      struct F { int count; char data[0]; };
      static_assert(sizeof(struct F) == sizeof(int));
      static_assert(sizeof(struct P)==5 && sizeof(wide)==16 && __alignof__(wide)==16);
      static __attribute__((unused)) __inline__ __signed__ int plus(__const__ int *__restrict__ p) {
        return *p + 1;
      }
      int alias(int) __asm__("lrcc_other");
      int alias(int x) {return x;}
      int data __asm__("lrcc_data") __attribute__((aligned(16))) = 40;
      int *ptr = &data;
      int main(void) {
        float n = __builtin_nanf("");
        if (n == n || !(__builtin_inff() > 1e30f)) return 2;
        __volatile__ int y = 9;
        __typeof__(*ptr) x = ({ int y = plus(ptr); y + 1; });
        wide w = (wide)x << 86;
        if (y != 9 || __alignof__(x) != 4 || (long)ptr % 16) return 1;
        return alias((int)(w >> 86));
      }
    C
    asm, err, status = Open3.capture3(compiler, "-std=gnu23", "-S", "-o", "-", "input.c")
    abort "incorrect asm name: #{err}" unless status.success? && asm.include?("\nlrcc_other:") && asm.include?("\nlrcc_data:")
    ["__attribute__((unused)) int x;", "int x asm(\"y\");",
     "__int128 x;", "int f(void){return ({42;});}"].each do |source|
      compile.call("c23", source, reject: true)
    end
    compile.call("gnu23", <<~C)
      __asm__(".text");
      int main(void) {
        int a = 37, result;
        asm("nop");
        __asm__ __volatile__("addl %1, %0" : "+r"(a) : "i"(2) : "cc","memory");
        asm("addl $1, %0" : "+m"(a));
        asm("addl %2, %0" : "=a"(result) : "0"(a), "r"(2) : "cc");
        asm volatile("" :: "r"(result) : "memory");
        return result;
      }
    C
    compile.call("gnu23", 'int f(void) { asm("" : "=r"(1)); }', reject: true)
    compile.call("gnu23", 'int f(void) { asm("" :: "z"(1)); }', reject: true)
    compile.call("c23", 'void f(void) { asm("nop"); }', reject: true)
    compile.call("c23", "int f(); int main(void) {return f(42);}", reject: true)
    compile.call("c23", "int f(x) int x; {return x;}", reject: true)
  end
end
