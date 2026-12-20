# pdftotext -layout n3220.pdf n3220.txt
# ruby tools/extract_constraints.rb n3220.txt
require "yaml"

section = nil
inside = false
ids = []
File.foreach(ARGV.fetch(0)) do |line|
  case line
  when /^\s*(6(?:\.\d+)+)\s+[A-Za-z_#]/
    section = $1
    inside = false
  when /^\s*Constraints\s*$/
    inside = true
  when /^\s*(?:Semantics|Description)\s*$/
    inside = false
  when /^(\d+)\s+(?!\s|EXAMPLE\b|NOTE\b)/
    ids << "#{section}p#{$1}" if inside
  end
end

inventory = YAML.safe_load_file("spec/constraints.yml").map { |row| row.fetch("paragraph") }
unless ids == inventory
  warn "Missing from inventory: #{(ids - inventory).join(' ')}"
  warn "Unexpected in inventory: #{(inventory - ids).join(' ')}"
  abort "Check paragraph order and duplicates (#{ids.size} extracted, #{inventory.size} recorded)"
end
puts "Matched #{ids.size} N3220 constraint paragraphs"

items = []
section = nil
File.foreach(ARGV.fetch(0)) do |line|
  break if line.match?(/^\s*J\.4\s+Locale-specific behavior/) && items.any?
  if line =~ /^\s*(J\.3\.\d+)\s+[A-Z]/
    section = $1
  elsif section && line =~ /^1?\s*\((\d+)\)\s+/
    items << "#{section}(#{$1})"
  end
end
expected = YAML.safe_load_file("spec/impl-defined.yml").map { |row| row.fetch("item") }
abort "J.3 inventory differs from N3220: #{(items - expected) + (expected - items)}" unless items == expected
puts "Matched #{items.size} N3220 J.3 items"
