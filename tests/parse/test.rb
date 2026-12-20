require "open3"

invalid = [
  "enum E : unsigned x;",
  "int f(void) { bad: int x = ; }",
  "typeof() x;",
  "unsigned _BitInt() n;",
  "static_assert();",
  "int n = {,};",
  "int f(void) { return (static int)1; }",
  "bool true;",
  "int f(int,) { return 0; }",
  "int variadic(..., int x);"
]
invalid.each do |text|
  _, err, status = Open3.capture3(ARGV.fetch(0), "-fsyntax-only", "-", stdin_data: text)
  abort "#{text}: #{status} #{err}" unless status.exitstatus == 1 && err.include?("error:")
end
