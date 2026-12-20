require "yaml"

features = YAML.safe_load_file("spec/features.yml")
constraints = YAML.safe_load_file("spec/constraints.yml")
problems = []
features.each do |f|
  next if f.fetch("status") == "pending"
  paths = [f.fetch("test"), *f["additional_tests"]]
  problems << f["feature"] unless paths.all? { |path| File.file?(path) }
end
constraints.each do |row|
  bad = row.fetch("invalid")
  next if File.file?(row.fetch("valid")) && File.file?(bad) &&
          File.read(bad).include?("expected-error {{#{row.fetch('diagnostic')}}}")
  problems << row["paragraph"]
end
puts "C23 features (design appendix B)"
features.group_by { |f| f["status"] }.each do |status, rows|
  puts "  #{status} #{rows.size}"
  rows.each { |row| puts "    #{row['feature']}" } unless status == "implemented"
end
puts "Tracking #{constraints.size} N3220 constraint paragraphs. Inventory incomplete."
abort "Missing diagnostic or test links\n#{problems.join("\n")}" unless problems.empty?
