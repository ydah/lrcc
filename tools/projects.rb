require "fileutils"
require "yaml"
require_relative "darwin"

build = ARGV.fetch(0, "build")
cc = "#{build}/lrcc"
darwin = RUBY_PLATFORM.include?("darwin")
projects = YAML.safe_load_file("spec/projects.yml")
projects.each do |name, project|
  next if project.fetch("coverage") == "pending"
  root = "tests/external/#{name}"
  unless Dir.exist?(root)
    FileUtils.mkdir_p("tests/external")
    system("git", "clone", "--depth", "1", project.fetch("repository"), root, exception: true)
  end
  dir = "#{build}/projects/#{name}"
  FileUtils.mkdir_p(dir)
  flags = ["-I#{root}", "-DNDEBUG"]
  if name == "lua"
    sources = ["#{root}/onelua.c"]
    args = [project.fetch("test")]
  else
    flags << "-DHAVE_UNISTD_H"
    sources = Dir["#{root}/*.c"].sort << project.fetch("test")
    args = []
  end
  if darwin
    # Avoid enabling intrinsics and half-precision math via Clang SDK probes.
    flags += %w[-D__GNUC_GNU_INLINE__ -D__has_builtin(x)=0 -D_Float16=float
                -D__STDC_NO_ATOMICS__=1 -DZ_NO_ADLER32_SIMD -DZ_NO_PCLMUL]
    sources.map! do |src|
      file = "#{dir}/#{File.basename(src)}.i"
      darwin_preprocess(src, file, flags)
      file
    end
    flags = []
  end
  exe = "#{dir}/#{name}"
  system(cc, *flags, *sources, "-o", exe, exception: true)
  system(exe, *args, exception: true)
  puts "#{name} smoke test passed"
end
