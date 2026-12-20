require "rbconfig"
require "tmpdir"

Dir.mktmpdir do |tmp|
  dir = File.join(tmp, "abi test")
  options = %W[--seed 1 --count 16 --out #{dir}]
  system(RbConfig.ruby, "tools/gen_abi_tests.rb", *options, exception: true)
  paths = %w[caller.c callee.c].map { |file| File.join(dir, file) }
  original = paths.map { |path| File.read(path) }
  system(RbConfig.ruby, "tools/abi.rb", ARGV.fetch(0), *options, exception: true)
  abort "nondeterministic ABI cases" unless paths.map { |path| File.read(path) } == original

  system(RbConfig.ruby, "tools/abi.rb", ARGV.fetch(0), "--float", "--count", "4", "--out", dir, exception: true)
  signatures = File.readlines(File.join(dir, "caller.c")).grep(/ probe\d+\(.*\);$/).first(4)
  %w[float double].each do |type|
    abort "missing #{type} return" unless signatures.any? { |s| s.start_with?("#{type} ") }
    spilled = signatures.any? do |s|
      s.scan(/(?:float|double) a\d+/).drop(8).any? { |arg| arg.start_with?(type) }
    end
    abort "missing stack-passed #{type}" unless spilled
  end
end

Dir.mktmpdir do |dir|
  host = ["cc"]
  host += %w[-arch x86_64] if RUBY_PLATFORM.include?("darwin")
  [host, [ARGV.fetch(0), "-std=gnu23", "-O1"]].permutation.each do |caller, callee|
    source = "tests/abi/packed.c"
    system(*callee, "-DCALLEE", "-c", source, "-o", "#{dir}/update.o", exception: true)
    system(*caller, source, "#{dir}/update.o", "-o", "#{dir}/packed", exception: true)
    system("#{dir}/packed", exception: true)
  end
end
