require "fileutils"
require "open3"
require "shellwords"

build = ARGV.fetch(0, "build")
seed = Integer(ENV.fetch("SEED", 1))
count = Integer(ENV.fetch("COUNT", 10000))
abort "COUNT must be positive" unless count.positive?
ref = Shellwords.split(ENV.fetch("REF_CC", "gcc-14"))
dir = "#{build}/differential-#{seed}"
FileUtils.mkdir_p(dir)
rng = Random.new(seed)

# Keep arithmetic unsigned, shift counts in range and divisors nonzero.
def expression(rng, depth)
  if depth.zero?
    return ["x", "y", "#{rng.rand(1 << 32)}U", "#{rng.rand(1 << 64)}UL"].sample(random: rng)
  end
  a = expression(rng, depth - 1)
  b = expression(rng, depth - 1)
  op = %w[+ - * / % & | ^ << >>].sample(random: rng)
  b = "(#{b} | 1U)" if %w[/ %].include?(op)
  b = "(#{b} & 31U)" if %w[<< >>].include?(op)
  "(#{a} #{op} #{b})"
end

def run(compiler, src, exe)
  system(*compiler, src, "-o", exe, exception: true)
  output, status = Open3.capture2(exe)
  abort "#{exe} failed with #{status}" unless status.success?
  output.lines
end

count.times.each_slice(250) do |indices|
  src = "#{dir}/cases.c"
  File.open(src, "w") do |f|
    f.puts "int printf(const char *, ...);"
    indices.each do |i|
      f.puts "unsigned long f#{i}(unsigned x, unsigned long y) { return #{expression(rng, 3)}; }"
    end
    f.puts "int main(void) {"
    indices.each do |i|
      f.puts %Q{printf("%lu\\n", f#{i}(#{rng.rand(1 << 32)}U, #{rng.rand(1 << 64)}UL));}
    end
    f.puts "return 0; }"
  end
  expected = run([*ref, "-O0"], src, "#{dir}/ref")
  abort "incomplete reference output" unless expected.size == indices.size
  actual = run(["#{build}/lrcc", "-O1"], src, "#{dir}/lrcc-out")
  next if actual == expected
  i = indices.each_index.find { |k| actual[k] != expected[k] }
  abort "seed #{seed}, #{src}, f#{indices[i]} expected #{expected[i].inspect}, got #{actual[i].inspect}" if i
  abort "unexpected extra output"
end
puts "#{count} unsigned expressions matched #{ref.join(' ')} (seed #{seed})"
