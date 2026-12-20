require "open3"
require "tmpdir"
require "rbconfig"

exec(RbConfig.ruby, "tools/abi.rb", *ARGV.drop(1)) if ARGV.first == "abi"

cc = File.expand_path(ARGV.fetch(0, "build/lrcc"))
def run(*cmd, code: 0)
  out, err, status = Open3.capture3(*cmd)
  abort "#{cmd.join(' ')}: #{status}, expected #{code}\n#{err}" unless status.exitstatus == code
  out
end

Dir.mktmpdir("run-", File.dirname(cc)) do |dir|
  Dir["tests/run/*.c"].sort.each do |src|
    exe = File.join(dir, File.basename(src, ".c"))
    %w[-O0 -O1].each do |level|
      run(cc, level, src, "-o", exe)
      run(exe, code: 42)
    end
  end
end
Dir["tests/sema/*.c"].sort.each { |src| run(cc, "-verify", "-fsyntax-only", src) }
Dir["tests/*/test.rb"].sort.each { |test| run(RbConfig.ruby, test, cc) }
Dir["tests/parse/**/*.c"].sort.each do |src|
  run(cc, "-fsyntax-only", src, code: src.end_with?(".fail.c") ? 1 : 0)
end
Dir["tests/parse/ast/*.txt"].each do |expected|
  got = run(cc, "-fdump-ast", expected.sub(/\.txt$/, ".c"))
  abort "#{expected}: unexpected AST\n#{got}" unless File.read(expected) == got
end
puts "lrcc tests passed"
