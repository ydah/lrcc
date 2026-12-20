require "digest"
require "fileutils"
require "open3"
require "tmpdir"
require "yaml"

gcc = "gcc-mirror/gcc/releases/gcc-15.1.0/gcc/testsuite/gcc.dg"
clang = "llvm/llvm-project/llvmorg-20.1.0/clang/test/C/C23"
cc = ARGV.fetch(0, "build/lrcc")
root = "tests/external/c23"
FileUtils.mkdir_p(root)
cases = YAML.safe_load_file("spec/c23.yml")
failed = []

Dir.mktmpdir do |dir|
  cases.each do |name, test|
    source = "#{root}/#{name}"
    if File.exist?(source)
      data = File.binread(source)
    else
      suite = name.start_with?("c23-") ? gcc : clang
      url = "https://raw.githubusercontent.com/#{suite}/#{name}"
      data, status = Open3.capture2("curl", "-fsSL", url, binmode: true)
      abort "Download failed for #{url}" unless status.success?
    end
    abort "Checksum mismatch for #{source}" unless Digest::SHA256.hexdigest(data) == test.fetch("sha256")
    File.binwrite(source, data) unless File.exist?(source)

    expected = test.fetch("errors", {})
    args = [cc, "-std=c23", *test["flags"], source]
    _, err, status = Open3.capture3(*args, "-S", "-o", File::NULL)
    actual = err.scan(/^(.*?):(\d+):\d+: error: (.*)$/).map { |path, line, msg| [path, line.to_i, msg] }
    errors = expected.map { |line, msg| [source, line, msg] }
    unless status.exitstatus == (errors.empty? ? 0 : 1) && actual == errors
      warn "#{source}: #{status}, expected #{expected.inspect}\n#{err}"
      failed << name
      next
    end
    if test["run"]
      exe = "#{dir}/#{name}.out"
      system(*args, "-o", exe, exception: true)
      system(exe, exception: true)
    end
  end
end
abort "Failed C23 cases: #{failed.join(', ')}" unless failed.empty?
puts "Passed #{cases.size} selected GCC and Clang C23 cases"
