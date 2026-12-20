require "tmpdir"
require "shellwords"

ref = Shellwords.split(ENV.fetch("ABI_CC", RUBY_PLATFORM.include?("darwin") ? "cc -arch x86_64" : "gcc-14"))
lrcc = [ARGV.fetch(0)]
Dir.mktmpdir do |dir|
  [ref, lrcc].permutation.each do |caller, callee|
    system(*callee, "-c", "tests/fp/callee.c", "-o", "#{dir}/callee.o", exception: true)
    system(*caller, "tests/fp/caller.c", "#{dir}/callee.o", "-lm", "-o", "#{dir}/probe", exception: true)
    system("#{dir}/probe", exception: true)
  end
end
