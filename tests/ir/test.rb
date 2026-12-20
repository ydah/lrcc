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

flow = <<~C
  int never(void);
  int f(int input) {
    int x = 6, y = x;
    if (x == 6) y *= 7;
    else { y = input; never(); }
    return y;
  }
C
plain = ir("-O0", flow)
abort plain unless %w[alloca load store jz label never].all? { |op| plain.include?(op) }
optimized = ir("-O1", flow)
abort optimized unless optimized.include?("const 42") && !optimized.match?(/alloca|load|store|jz|jmp|label|never|copy/)

loop_ir = ir("-O1", "int f(int n) { int x = 1; while (n--) x *= 2; return x; }")
abort loop_ir unless loop_ir.include?("phi") && !loop_ir.match?(/alloca|load|store|copy/)
dead = ir("-O1", "int f(int n) { n + 1; return n; }")
abort dead if dead.include?("+")
["volatile int", "V"].each do |qual|
  reads = ir("-O1", "typedef volatile int V; int f(void){ #{qual} x = 1; x; return x; }")
  abort reads unless reads.scan(/load/).size == 2 && reads.include?("store")
end
atomic = ir("-O1", "int f(void){ _Atomic int x = 1; x; return x; }")
abort atomic unless atomic.scan(/atomic_load/).size == 2
escaped = ir("-O1", "void change(int *); int f(void){ int x = 1; change(&x); return x; }")
abort escaped unless escaped.include?("load") && escaped.include?("store")
jump = ir("-O1", "int setjmp(void); int f(void){ int x = 1; setjmp(); return x; }")
abort jump unless jump.include?("load")

def asm(level, src)
  out, err, status = Open3.capture3(ARGV.fetch(0), level, "-S", "-", "-o", "-", stdin_data: src)
  abort err unless status.success?
  out
end

calc = "int f(int x, int y) { if (x < y) return (x + 2) * (y - 1); return 0; }"
before = asm("-O0", calc)
after = asm("-O1", calc)
abort after unless after.match?(/%r1[01]/) && after.scan(/\(%rbp\)/).size < before.scan(/\(%rbp\)/).size
abort after if after.match?(/movabsq|setl|movq %rax, %rax/)
