require "open3"
require "tmpdir"

compiler = File.expand_path(ARGV.fetch(0))
Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    run = lambda do |*args, fail: false|
      out, err, status = Open3.capture3(compiler, *args)
      unless status.exited? && (fail ? !status.success? && !err.empty? : status.success?)
        abort "lrcc #{args.join(' ')}: #{status}\n#{err}"
      end
      out
    end

    path = {"PATH" => "#{File.dirname(compiler)}:#{ENV.fetch("PATH")}"}
    _, err, status = Open3.capture3(path, "lrcc", "-E", "-", stdin_data: "#include <stddef.h>\n")
    abort "headers unavailable via PATH: #{err}" unless status.success?

    source = "input file.c"
    text = "int main(void) { return 6*7; }\n"
    File.write(source, text)
    run.call("-S", source)
    abort "missing assembly" unless File.read("input file.s").include?("main")
    elf = run.call("--target=x86_64-linux-gnu", "-S", "-o", "-", source)
    abort "missing Linux assembly" unless elf.include?(".note.GNU-stack")
    debug = run.call("-g", "-S", "-o", "-", source)
    abort "missing debug locations" unless debug.include?('.file 1 "input file.c"') && debug.include?(".loc 1 1 ")
    run.call("-g", "-c", source)
    run.call("input file.o", "-o", "program")
    _, err, status = Open3.capture3("./program")
    abort "expected 42: #{err}" unless status.exitstatus == 42

    File.write("helper.c", "int helper(void) { return 1; }\n")
    run.call(source, "helper.c")
    abort "missing executable" unless File.executable?("a.out")
    run.call(source, "-o", "/dev/null")
    run.call("helper.c", "-o", "/dev/null", fail: true)
    run.call("-S", source, "-o", "/dev/null")
    File.link(source, "hardlink")
    run.call("-c", source, "-o", "hardlink", fail: true)
    run.call("-std=c23", "-fsyntax-only", "-x", "cpp-output", source)
    File.write("math.c", "double ceil(double); int main(void) { return (int)ceil(41.5); }\n")
    run.call("-lm", "math.c", "-o", "math")
    _, err, status = Open3.capture3("./math")
    abort "expected ceil(41.5) == 42: #{err}" unless status.exitstatus == 42
    File.write("extra.c", "int x;;\n")
    run.call("-std=gnu23", "-fsyntax-only", "extra.c")
    run.call("-std=gnu23", "-std=c23", "-fsyntax-only", "extra.c", fail: true)
    File.write("value.i", "VALUE\n")
    result = run.call("-E", "-P", "-D", "VALUE=42", "value.i", "-x", "c", "value.i")
    abort "incorrect language override" unless result.split == ["VALUE", "42"]
    run.call("-S", "-o", source, source, fail: true)
    abort "overwrote source" unless File.read(source) == text
    run.call("-c", source, "helper.c", "-o", "bad.o", fail: true)
    %w[x y].each do |path|
      Dir.mkdir(path)
      File.write("#{path}/lib.c", "int #{path}(void) { return 1; }\n")
    end
    {"-S" => "lib.s", "-c" => "lib.o"}.each do |flag, name|
      File.write(name, "original")
      run.call(flag, "x/lib.c", "y/lib.c", fail: true)
      abort "overwrote #{name}" unless File.read(name) == "original"
    end
    run.call("-S", "-o", "missing/path", source, fail: true)
    run.call("-S", "missing.c", fail: true)
    run.call("-invalid", source, fail: true)
    run.call(source, "-o", fail: true)
    run.call(fail: true)
    File.write("broken.c", "int main(void) { return *; }\n")
    run.call("-S", "-o", "input file.s", "broken.c", fail: true)
    abort "overwrote good output" unless File.read("input file.s").include?("main")
    File.write("included.h", "#error from header\n")
    File.write("verify.c", %Q{#include "included.h" // expected-error {{from header}}\n})
    run.call("-verify", "verify.c", fail: true)
    File.write("verify.c", %Q{#error from source // expected-error {{from source}}\n})
    run.call("-verify", "verify.c")
    File.write("verify.c", %q{int f(void) { "// expected-no-diagnostics"; return 1; }})
    run.call("-verify", "verify.c", fail: true)
    File.write("verify.c", %q{int f(void) { "// expected-error {{bogus}}"; return 1; } // expected-no-diagnostics})
    run.call("-verify", "verify.c")
    abort "temporary files left over" unless Dir.glob(".lrcc-*").empty?
  end
end
