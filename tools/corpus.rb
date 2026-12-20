require "fileutils"
require "shellwords"
require_relative "cmp_tokens"

compare = ARGV.delete("--compare")

lrcc = ARGV.fetch(0, "build/lrcc")
cpp = Shellwords.split(ENV.fetch("CPP", "gcc-14"))
cpp += %w[-E -std=c23 -U__GNUC__ -U__GNUC_MINOR__ -U__GNUC_PATCHLEVEL__]
cpp += %w[-U__clang__ -U__clang_major__ -U__clang_minor__]
if compare
  cpp += %w[-P -D__STDC_NO_ATOMICS__=1 -D__has_builtin(x)=0]
  includes = Shellwords.split(ENV.fetch("CORPUS_INCLUDES",
    "-nostdinc -isystem include -isystem /usr/include/x86_64-linux-gnu -isystem /usr/include"))
else
  cpp += ["-D__attribute__(x)=", "-D__typeof__=typeof"]
  includes = []
end
dir = "build/corpus"
FileUtils.mkdir_p(dir)
headers = %w[
  assert complex ctype errno fenv float inttypes limits locale math setjmp
  signal stdarg stdbool stddef stdint stdio stdlib string threads time uchar
  wchar wctype dirent dlfcn fcntl fnmatch glob poll pthread regex sched
  semaphore sys/mman sys/socket sys/stat sys/time sys/types unistd
]
File.write("#{dir}/headers.c", headers.map { |h| "#include <#{h}.h>\n" }.join)

check = lambda do |source, flags = []|
  path = "#{dir}/#{File.basename(source, '.c')}.i"
  system(*cpp, *includes, *flags, source, out: path) or abort "preprocessing failed for #{source}"
  if compare
    actual = path + ".lrcc"
    system(lrcc, "-E", "-P", *includes, *flags, source, out: actual, exception: true)
    compare_tokens(path, actual)
    system(lrcc, "-fsyntax-only", *includes, *flags, source, exception: true)
  else
    system(lrcc, "-fsyntax-only", "-x", "cpp-output", path, exception: true)
  end
end

check.call("#{dir}/headers.c")
puts "Parsed #{headers.size} headers"

%w[lua/lua madler/zlib].each do |repo|
  name = File.basename(repo)
  root = "tests/external/#{name}"
  unless Dir.exist?(root)
    system("git", "clone", "--depth", "1", "https://github.com/#{repo}", root, exception: true)
  end
  files = Dir["#{root}/*.c"]
  abort "no C sources found in #{root}" if files.empty?
  flags = ["-I#{root}"]
  flags << "-DLUA_USE_LINUX" if name == "lua"
  files.each { |file| check.call(file, flags) }
  puts "Parsed #{files.size} #{name} files"
end
