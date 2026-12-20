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

    source = "input file.c"
    text = "int main(void) { return 6*7; }\n"
    File.write(source, text)
    run.call("-S", source)
    abort "missing assembly" unless File.read("input file.s").include?("main")
    elf = run.call("--target=x86_64-linux-gnu", "-S", "-o", "-", source)
    abort "missing Linux assembly" unless elf.include?(".note.GNU-stack")
    run.call("-c", source)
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
    File.write("value.i", "VALUE\n")
    result = run.call("-E", "-P", "-D", "VALUE=42", "value.i", "-x", "c", "value.i")
    abort "incorrect language override" unless result.split == ["VALUE", "42"]
    run.call("-S", "-o", source, source, fail: true)
    abort "overwrote source" unless File.read(source) == text
    run.call("-c", source, "helper.c", "-o", "bad.o", fail: true)
    run.call("-S", "-o", "missing/path", source, fail: true)
    run.call("-S", "missing.c", fail: true)
    run.call("-invalid", source, fail: true)
    run.call(source, "-o", fail: true)
    run.call(fail: true)
    File.write("broken.c", "int main(void) { return *; }\n")
    run.call("-S", "-o", "input file.s", "broken.c", fail: true)
    abort "overwrote good output" unless File.read("input file.s").include?("main")
    abort "temporary files left over" unless Dir.glob(".lrcc-*").empty?
  end
end
