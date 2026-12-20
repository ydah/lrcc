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
end
