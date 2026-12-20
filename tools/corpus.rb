require "fileutils"
require "shellwords"

lrcc = ARGV.fetch(0, "build/lrcc")
cpp = Shellwords.split(ENV.fetch("CPP", "gcc-14"))
cpp += %w[-E -std=c23 -U__GNUC__ -U__GNUC_MINOR__ -U__GNUC_PATCHLEVEL__]
cpp += %w[-U__clang__ -U__clang_major__ -U__clang_minor__]
cpp += ["-D__attribute__(x)=", "-D__typeof__=typeof"]
dir = "build/corpus"
FileUtils.mkdir_p(dir)
headers = %w[
  assert complex ctype errno fenv float inttypes limits locale math setjmp
  signal stdarg stdbool stddef stdint stdio stdlib string threads time uchar
  wchar wctype dirent dlfcn fcntl fnmatch glob poll pthread regex sched
  semaphore sys/mman sys/socket sys/stat sys/time sys/types unistd
]
File.write("#{dir}/headers.c", headers.map { |h| "#include <#{h}.h>\n" }.join)

def check(lrcc, cpp, dir, source)
  path = "#{dir}/#{File.basename(source, '.c')}.i"
  system(*cpp, source, out: path) or abort "preprocessing failed for #{source}"
  system(lrcc, "-fsyntax-only", "-x", "cpp-output", path) or abort "parsing failed for #{path}"
end

check(lrcc, cpp, dir, "#{dir}/headers.c")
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
  files.each { |file| check(lrcc, cpp + flags, dir, file) }
  puts "Parsed #{files.size} #{name} files"
end
