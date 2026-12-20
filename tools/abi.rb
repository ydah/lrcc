require "open3"
require "shellwords"
require_relative "gen_abi_tests"

lrcc = ARGV.first && !ARGV.first.start_with?("-") ? ARGV.shift : "build/lrcc"
dir, expected = Abi.generate(ARGV)
reference = ENV.fetch("ABI_CC", RUBY_PLATFORM.include?("darwin") ? "cc -arch x86_64" : "gcc-14")
cc = Shellwords.split(reference)
compilers = { "ref" => cc, "lrcc" => [lrcc] }
compilers.each do |label, command|
  %w[caller callee].each do |part|
    system(*command, "-c", "#{dir}/#{part}.c", "-o", "#{dir}/#{part}-#{label}.o", exception: true)
  end
end

compilers.keys.product(compilers.keys).each do |caller, callee|
  exe = "#{dir}/#{caller}-#{callee}"
  system(*cc, "#{dir}/caller-#{caller}.o", "#{dir}/callee-#{callee}.o", "-o", exe, exception: true)
  out, status = Open3.capture2([exe, exe], binmode: true)
  abort "#{exe}: #{status}" unless status.success?
  offset = 0
  expected.each_with_index do |bytes, i|
    got = out.byteslice(offset, bytes.size)
    abort "#{exe}: probe#{i} expected #{bytes.inspect}, got #{got.inspect}" unless bytes == got
    offset += bytes.size
  end
  abort "#{exe}: unexpected trailing output" unless out.bytesize == offset
end
puts "Passed #{expected.size} ABI cases across all four compiler combinations"
