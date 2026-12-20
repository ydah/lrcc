require "tmpdir"

Dir.mktmpdir do |dir|
  source = "tests/atomic/contention.c"
  object = "#{dir}/update.o"
  program = "#{dir}/threads"
  cc = ["cc"]
  cc += %w[-arch x86_64] if RUBY_PLATFORM.include?("darwin")
  system(ARGV.fetch(0), "-O1", "-c", source, "-o", object, exception: true)
  system(*cc, "-pthread", source, object, "-o", program, exception: true)
  system(program, exception: true)
end
