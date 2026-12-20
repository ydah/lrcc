require "fileutils"
require "open3"
require "shellwords"

build = ARGV.fetch(0)
dir = "#{build}/grammar"
FileUtils.mkdir_p(dir)
lrama = Shellwords.split(ENV.fetch("LRAMA", "bundle exec lrama"))
%w[src/parse/c23.y src/pp/expr.y].each do |grammar|
  name = File.basename(grammar, ".y")
  base = "#{dir}/#{name}"
  system(*lrama, "-W", "--warnings=counterexamples", "-r", "all", "--report-file=#{base}.output",
         "--diagram=#{base}.html", "--graph-snapshot=#{base}.json", "-o", File::NULL, grammar, exception: true)
  abort "Missing diagram for #{grammar}" unless File.size?("#{base}.html")
  system(*lrama, "--only-preprocess", grammar, out: "#{base}.y", exception: true)
  system(*lrama, "diff", "--exit-code", "--new-lr-type=ielr", "#{base}.json", "#{base}.y", exception: true)
  system(*lrama, "interpret", "--assert", "--no-eof", grammar, "tests/grammar/#{name}.txt", exception: true)
end

seed = Integer(ENV.fetch("SEED", 1))
count = Integer(ENV.fetch("COUNT", 512))
abort "COUNT must be positive" unless count.positive?
system(*lrama, "random-sentence", "--concrete", "--token-map=tests/grammar/tokens.json", "--length=24",
       "--count=#{count}", "--seed=#{seed}", "src/pp/expr.y", out: "#{dir}/expressions.txt", exception: true)
expressions = File.readlines("#{dir}/expressions.txt", chomp: true)
abort "Expected #{count} expressions" unless expressions.size == count
source = expressions.each_with_index.map do |expr, i|
  # Parse unsafe divisors and shift counts only in short-circuited operands.
  expr = "0 && (#{expr})" if expr.match?(%r{[/%]|<<|>>})
  "#if #{expr}\npass_#{i}\n#else\nfail_#{i}\n#endif\n"
end.join
File.write("#{dir}/expressions.c", source)
ref = Shellwords.split(ENV.fetch("REF_CC", "cc"))
expected, status = Open3.capture2(*ref, "-w", "-E", "-P", "#{dir}/expressions.c")
abort "Reference preprocessing failed" unless status.success?
actual, status = Open3.capture2("#{build}/lrcc", "-E", "-P", "#{dir}/expressions.c")
abort "lrcc preprocessing failed" unless status.success?
expected = expected.split
actual = actual.split
abort "Wrong result count" unless expected.size == count && actual.size == count
expressions.each_with_index do |expr, i|
  abort "Expression #{i}: #{expr} (#{actual[i]}, expected #{expected[i]})" unless actual[i] == expected[i]
end
puts "Matched #{count} preprocessing conditions (seed #{seed})"
