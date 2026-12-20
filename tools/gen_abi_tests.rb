require "fileutils"
require "optparse"

module Abi
  WIDTHS = {
    "signed char" => 8, "unsigned char" => 8,
    "short" => 16, "unsigned short" => 16,
    "int" => 32, "unsigned int" => 32,
    "long" => 64, "unsigned long" => 64,
    "long long" => 64, "unsigned long long" => 64,
    "int *" => nil
  }.freeze

  Value = Struct.new(:type, :literal, :bytes) do
    def observe(name)
      # Pointer addresses vary under ASLR. Check identity in the receiving process.
      return "putchar(#{name} == #{literal});" if type == "int *"
      "report((unsigned char *)&#{name}, sizeof(#{name}));"
    end
  end

  def self.value(rng)
    type = WIDTHS.keys.sample(random: rng)
    width = WIDTHS.fetch(type)
    return Value.new(type, "&shared[#{rng.rand(32)}]", "\x01") unless width

    unsigned = type.start_with?("unsigned")
    number = rng.rand(1 << width)
    number -= 1 << (width - 1) unless unsigned
    literal = unsigned ? "#{number}ULL" : "#{number}LL"
    literal = "(-9223372036854775807LL - 1)" if number == -(1 << 63)
    Value.new(type, "(#{type})#{literal}", [number].pack("Q<").byteslice(0, width / 8))
  end

  def self.mixed_value(rng, index)
    return value(rng) if index.odd?
    single = index % 4 == 0
    # Use at most 16 or 40 significant bits so both types represent their inputs exactly.
    limit = 1 << (single ? 15 : 39)
    number = (2 * rng.rand(-limit...limit) + 1).fdiv(1 << rng.rand(1..12))
    Value.new(single ? "float" : "double", single ? "#{number}f" : number.to_s,
              [number].pack(single ? "e" : "E"))
  end

  def self.generate(argv)
    seed = 1
    count = 1000
    out = "build/abi"
    mixed = false
    OptionParser.new do |opts|
      opts.on("--float") { mixed = true }
      opts.on("--seed N", Integer) { |n| seed = n }
      opts.on("--count N", Integer) { |n| count = n }
      opts.on("--out DIR") { |dir| out = dir }
    end.parse!(argv)
    abort "unexpected arguments: #{argv.join(' ')}" unless argv.empty?
    abort "--count must be positive" unless count.positive?

    rng = Random.new(seed)
    common = <<~C
      int putchar(int);
      static void report(unsigned char *bytes, int size) {
          for (int i = 0; i < size; ++i) putchar(bytes[i]);
      }
    C
    caller = common + "int shared[32];\n"
    callee = common + "extern int shared[32];\n"
    body = +"int main(void) {\n"
    expected = Array.new(count) do |i|
      if mixed
        # Start by overflowing both the six integer and eight SSE registers.
        args = Array.new(20 - i % 21) { |k| mixed_value(rng, i + k) }
        result = mixed_value(rng, i)
      else
        args = Array.new(i % 13) { value(rng) }
        result = value(rng)
      end
      params = args.each_with_index.map { |arg, k| "#{arg.type} a#{k}" }
      signature = "#{result.type} probe#{i}(#{args.empty? ? 'void' : params.join(', ')})"
      caller << "#{signature};\n"
      callee << "#{signature} {\n"
      args.each_with_index { |arg, k| callee << "    #{arg.observe("a#{k}")}\n" }
      callee << "    return #{result.literal};\n}\n"
      body << "    #{result.type} r#{i} = probe#{i}(#{args.map(&:literal).join(', ')});\n"
      body << "    #{result.observe("r#{i}")}\n"
      args.map(&:bytes).join + result.bytes
    end
    FileUtils.mkdir_p(out)
    File.write(File.join(out, "caller.c"), caller + body + "    return 0;\n}\n")
    File.write(File.join(out, "callee.c"), callee)
    [out, expected]
  end
end

Abi.generate(ARGV) if $PROGRAM_NAME == __FILE__
