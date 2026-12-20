require "fileutils"
require "rbconfig"

build = ARGV.fetch(0, "build")
darwin = RUBY_PLATFORM.include?("darwin")
sources = Dir["src/*/*.c", "src/target/*/*.c"].sort << "#{build}/gen/parser.c"
flags = %W[-I. -I#{build}/gen -DNDEBUG]
host = ["cc"]
if darwin
  # The macOS SDK needs Clang's preprocessor. Only the Linux bootstrap tests lrcc's PP.
  puts "macOS bootstrap uses Clang for SDK preprocessing"
  host += %w[-arch x86_64]
  FileUtils.mkdir_p("#{build}/preprocessed")
  sources.map! do |src|
    file = "#{build}/preprocessed/#{File.basename(src)}.i"
    system("clang", "-arch", "x86_64", "-std=c17", "-Iinclude", "-w", *flags,
           "-E", "-U__GNUC__", "-D_VA_LIST_T", "-include", "stdarg.h", "-D_FORTIFY_SOURCE=0", "-D_DARWIN_NO_64_BIT_INODE",
           "-D_Nullable=", "-D_Nonnull=", "-D_Null_unspecified=", "-D__restrict=restrict",
           "-D__attribute__(x)=", "-D__asm(x)=", "-D__asm__(x)=", "-D__inline=inline",
           "-fno-blocks", src, "-o", file, exception: true)
    file
  end
  flags = []
end

def compile(compiler, dir, flags, sources)
  FileUtils.mkdir_p(dir)
  sources.map do |source|
    asm = "#{dir}/#{File.basename(source)}.s"
    system(compiler, *flags, "-S", source, "-o", asm, exception: true)
    asm
  end
end

compiler = "#{build}/lrcc"
[2, 3].each do |n|
  dir = "#{build}/stage#{n}"
  puts "Building stage #{n}"
  assembly = compile(compiler, dir, flags, sources)
  compiler = "#{dir}/lrcc"
  FileUtils.cp_r("#{build}/include/.", "#{dir}/include")
  system(*host, *assembly, "-o", compiler, exception: true)
end
stage2 = compile("#{build}/stage2/lrcc", "#{build}/stage2/check", flags, sources)
stage3 = compile("#{build}/stage3/lrcc", "#{build}/stage3/check", flags, sources)
stage2.zip(stage3).each do |a, b|
  abort "Different assembly in #{a} and #{b}" unless FileUtils.compare_file(a, b)
end
puts "Identical stage 2 and stage 3 output for #{stage2.size} files"
system(RbConfig.ruby, "tools/run_tests.rb", "#{build}/stage2/lrcc", exception: true)
