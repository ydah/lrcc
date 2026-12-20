require "tmpdir"

Dir.mktmpdir do |dir|
  source = "tests/tls/isolation.c"
  cc = ["cc"]
  cc += %w[-arch x86_64] if RUBY_PLATFORM.include?("darwin")
  %w[-O0 -O1].each do |level|
    object = "#{dir}/tls.o"
    exe = "#{dir}/threads"
    system(ARGV.fetch(0), level, "-c", source, "-o", object, exception: true)
    system(*cc, "-pthread", source, object, "-o", exe, exception: true)
    system(exe, exception: true)
  end
end
