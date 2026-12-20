require "fileutils"
require "tmpdir"

build = ARGV.fetch(0)
archive = File.expand_path("#{build}/lrcc.tar.gz")
Dir.mktmpdir do |dir|
  root = "#{dir}/lrcc"
  FileUtils.mkdir_p("#{root}/build/gen")
  FileUtils.mkdir_p("#{root}/tests")
  FileUtils.cp_r(%w[Makefile Gemfile Gemfile.lock src include tools docs spec] + Dir["README.md"], root)
  FileUtils.cp_r(Dir["tests/*"] - ["tests/external"], "#{root}/tests")
  # The generated C includes its own header by the relative build/gen path.
  %w[parser.c parser.h parser.output].each do |file|
    FileUtils.cp("build/gen/#{file}", "#{root}/build/gen")
  end
  system({"COPYFILE_DISABLE" => "1"}, "tar", "-czf", archive, "-C", dir, "lrcc", exception: true)
end
puts archive
