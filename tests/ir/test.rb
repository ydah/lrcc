require "open3"

def ir(level, src)
  out, err, status = Open3.capture3(ARGV.fetch(0), level, "-fdump-ir", "-", stdin_data: src)
  abort err unless status.success?
  out
end

src = "int main(void) { return (2 + 4) * 7; }"
abort "missing unoptimized multiply" unless ir("-O0", src).include?(" = * ")
folded = ir("-O1", src)
abort folded unless folded.lines.map(&:strip) == ["function main", "%5 = const 42", "ret %5"]
side_effect = ir("-O1", "int f(void); int g(void) { return f(), 2 + 3; }")
abort side_effect unless side_effect.include?("call f") && side_effect.include?("const 5")
