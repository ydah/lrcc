require "fileutils"
require "open3"
require "shellwords"

root = "tests/external/C11parser"
unless Dir.exist?(root)
  FileUtils.mkdir_p("tests/external")
  system("git", "clone", "--depth", "1", "https://github.com/jhjourdan/C11parser", root, exception: true)
end
files = Dir["#{root}/tests/*.c"].sort
abort "Expected at least 43 tests, found #{files.size}" if files.size < 43
cc = ARGV.fetch(0, "build/lrcc")
cpp = Shellwords.split(ENV.fetch("CPP", "gcc-14"))
files.each do |file|
  name = File.basename(file)
  reject = name.end_with?(".fail.c") || name == "atomic_parenthesis.c"
  reject = false if name == "bitfield_declaration_ambiguity.fail.c"
  if File.read(file).match?(/^\s*#\s*include/)
    path = "build/#{name}.i"
    system(*cpp, "-E", "-std=c23", "-U__GNUC__", "-U__GNUC_MINOR__", "-U__GNUC_PATCHLEVEL__", "-U__clang__", "-U__clang_major__", "-U__clang_minor__", "-D__attribute__(x)=",
           "-D__typeof__=typeof", file, out: path, exception: true)
    file = path
  end
  _, err, status = Open3.capture3(cc, "-fsyntax-only", file)
  abort "#{file}: #{status}\n#{err}" unless status.exitstatus == (reject ? 1 : 0)
end
puts "Passed #{files.size} Jourdan and Pottier parser tests"
