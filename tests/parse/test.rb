require "open3"

cc = ARGV.fetch(0)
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
  _, err, status = Open3.capture3(cc, "-fsyntax-only", "-", stdin_data: text)
  abort "#{text}: #{status} #{err}" unless status.exitstatus == 1 && err.include?("error:")
end

source = "#if 6 * 7 == 42\nint answer;\n#endif\n"
out, trace, status = Open3.capture3(cc, "--trace-parser", "-fdump-ast", "-", stdin_data: source)
abort trace unless status.success? && trace.include?("Reducing stack by rule") &&
  trace.include?("2:5: answer") && trace.include?("1:5: 6") && trace.include?("1:5: 42")
plain, err, status = Open3.capture3(cc, "-fdump-ast", "-", stdin_data: source)
abort "trace changed the AST or leaked into normal output" unless status.success? && plain == out && err.empty?
_, err, status = Open3.capture3(cc, "-fsyntax-only", "-", stdin_data: "int f(void){return x->42;}")
abort err unless status.exitstatus == 1 && err.include?("unexpected number, expecting identifier")
_, err, status = Open3.capture3(cc, "-fsyntax-only", "-", stdin_data: "int f(void){return + ; + ;}")
abort err unless status.exitstatus == 1 && err.scan("syntax error").size == 2

source = "typedef int T; int f(void){return T;} int ok;"
out, err, status = Open3.capture3(cc, "-fdump-ast", "-", stdin_data: source)
abort err unless status.exitstatus == 1 && err.include?("'T': syntax error, unexpected typedef name") &&
  out.include?("(id ok)") && !out.include?("(id f)")

deep = "int x = #{'(' * 11_000}1#{')' * 11_000};"
_, err, status = Open3.capture3(cc, "-fsyntax-only", "-", stdin_data: deep)
abort err unless status.success?
