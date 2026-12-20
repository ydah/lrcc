require "fileutils"
require "tmpdir"

build = ARGV.fetch(0)
archive = File.expand_path("#{build}/lrcc.tar.gz")
Dir.mktmpdir do |dir|
  root = "#{dir}/lrcc"
  FileUtils.mkdir_p("#{root}/build/gen")
  FileUtils.mkdir_p("#{root}/tests")
  FileUtils.cp_r(%w[Makefile Gemfile Gemfile.lock src include tools spec README.md], root)
  FileUtils.mkdir_p("#{root}/docs")
  FileUtils.cp(%w[docs/design.md docs/procedure.md docs/impl-defined.md], "#{root}/docs")
  FileUtils.cp_r(Dir["tests/*"] - ["tests/external"], "#{root}/tests")
  %w[parser.c parser.h parser.output expr.c expr.output].each do |file|
    FileUtils.cp("build/gen/#{file}", "#{root}/build/gen")
  end
  system({"COPYFILE_DISABLE" => "1"}, "tar", "--no-xattrs", "-czf", archive, "-C", dir, "lrcc", exception: true)
end
puts archive
