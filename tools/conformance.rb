require "yaml"
require "tmpdir"

strict = ARGV.delete("--strict")
abort "usage: ruby tools/conformance.rb [--strict] [compiler]" if ARGV.size > 1
cc = ARGV.fetch(0, "build/lrcc")
features = YAML.safe_load_file("spec/features.yml")
constraints = YAML.safe_load_file("spec/constraints.yml")
choices = YAML.safe_load_file("spec/impl-defined.yml")
sections = [2, 12, 2, 14, 4, 13, 2, 2, 7, 1, 11, 55, 6]
items = sections.each_with_index.flat_map do |count, index|
  (1..count).map { |n| "J.3.#{index + 2}(#{n})" }
end
documented = File.read("docs/impl-defined.md").scan(/^- (J\.3\.\d+\(\d+\)) \S/).flatten
abort "Incomplete or out-of-order J.3 documentation" unless documented == items
abort "Incomplete or out-of-order J.3 inventory" unless choices.map { |row| row.fetch("item") } == items
choices.each do |row|
  abort "Invalid J.3 item: #{row}" if row.fetch("summary").to_s.empty? ||
    !%w[compiler target runtime unsupported].include?(row.fetch("owner"))
end
puts "N3220 J.3 documentation: #{items.size} items (#{choices.count { |r| r["owner"] == "unsupported" }} marked unsupported)"
problems = []
features.each do |f|
  next if f.fetch("status") == "pending"
  paths = [f.fetch("test"), *f["additional_tests"]]
  problems << f["feature"] unless paths.all? { |path| File.file?(path) }
end

ids = constraints.map { |row| row.fetch("paragraph") }
abort "Incomplete or duplicate N3220 paragraphs" unless ids.uniq.size == 159 && ids.size == 159
gaps = []
functional = []
checks = []
constraints.each do |row|
  id = row.fetch("paragraph")
  functional << row["functional"] if row["functional"]
  if row.slice("valid", "invalid", "diagnostic").empty?
    gaps << "#{id} #{row.fetch('summary')}"
    next
  end
  good, bad, diagnostic = row.fetch_values("valid", "invalid", "diagnostic")
  unless File.file?(good) && File.file?(bad) && File.read(bad).include?("expected-error {{#{diagnostic}}}")
    problems << id
    next
  end
  checks << ["-S", "-o", File::NULL, good] << ["-verify", *row["invalid_flags"], bad]
end

abort "Missing diagnostic or test links\n#{problems.join("\n")}" unless problems.empty?
checks.uniq.each do |args|
  abort "Failed: #{args.last}" unless system(cc, *args)
end
Dir.mktmpdir("conformance-", File.dirname(cc)) do |dir|
  functional.uniq.each do |src|
    exe = File.join(dir, File.basename(src, ".c"))
    system(cc, src, "-o", exe, exception: true)
    system(exe)
    abort "Failed: #{src} (#{$?})" unless $?.exitstatus == 42
  end
end
puts "C23 features (design appendix B)"
features.group_by { |f| f["status"] }.each do |status, rows|
  puts "  #{status} #{rows.size}"
  rows.each { |row| puts "    #{row['feature']}" } unless status == "implemented"
end
puts "N3220 paragraphs with a passing diagnostic and valid example: #{ids.size - gaps.size}/#{ids.size}"
puts "Paragraphs with additional runtime checks: #{functional.size}"
puts "Missing test pairs: #{gaps.size}", gaps
exit 1 if strict && !gaps.empty?
