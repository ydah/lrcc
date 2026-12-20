require "fileutils"
require "digest"
require "open3"
require "yaml"
require_relative "darwin"

build = ARGV.fetch(0, "build")
cc = "#{build}/lrcc"
darwin = RUBY_PLATFORM.include?("darwin")
projects = YAML.safe_load_file("spec/projects.yml")
projects = {ARGV[1] => projects.fetch(ARGV[1])} if ARGV[1]
projects.each do |name, project|
  archive = project["archive"]
  root = "tests/external/#{archive ? File.basename(archive, ".zip") : name}"
  if archive
    unless %w[sqlite3.c shell.c sqlite3.h sqlite3ext.h].all? { |file| File.file?("#{root}/#{file}") }
      zip = "#{build}/#{File.basename(archive)}"
      system("curl", "-fsSL", archive, "-o", zip, exception: true)
      abort "Invalid checksum for #{zip}" unless Digest::SHA256.file(zip).hexdigest == project.fetch("sha256")
      system("unzip", "-qo", zip, "-d", "tests/external", exception: true)
    end
  elsif !Dir.exist?(root)
    FileUtils.mkdir_p("tests/external")
    system("git", "clone", "--depth", "1", project.fetch("repository"), root, exception: true)
  end
  dir = "#{build}/projects/#{name}"
  FileUtils.mkdir_p(dir)
  flags = ["-I#{root}", "-DNDEBUG"]
  case name
  when "lua"
    sources = ["#{root}/onelua.c"]
    args = [project.fetch("test")]
  when "sqlite"
    flags += %w[-DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION]
    flags += %w[-U__APPLE__ -D__has_extension(x)=0] if darwin
    sources = ["#{root}/sqlite3.c", "#{root}/shell.c"]
  when "zlib"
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
  flags << "-std=gnu23" if name == "sqlite"
  flags << "-lm" if name == "sqlite" || name == "lua"
  exe = "#{dir}/#{name == "sqlite" ? "sqlite3" : name}"
  system(cc, *flags, *sources, "-o", exe, exception: true)
  if name == "sqlite"
    out, status = Open3.capture2(exe, "-batch", "-init", File::NULL, ":memory:",
                                stdin_data: File.read(project.fetch("test")))
    abort "SQLite test failed (#{status})\n#{out}" unless status.success? && out == File.read(project.fetch("expected"))
  else
    system(exe, *args, exception: true)
  end
  puts "#{name} smoke test passed"
end
