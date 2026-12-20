require "open3"
require "tmpdir"

compiler = File.expand_path(ARGV.fetch(0))
Dir.mktmpdir do |dir|
  path = File.join(dir, "input.c")
  pp = lambda do |input, *opts, bad: nil, markers: false|
    File.binwrite(path, input)
    args = [compiler, "-E", *("-P" unless markers), *opts, path]
    out, err, status = Open3.capture3(*args)
    if bad
      abort "expected #{bad.inspect}, got #{err.inspect}" unless status.exitstatus == 1 && err.match?(bad)
    else
      abort "#{input}\n#{err}" unless status.success?
    end
    out.strip
  end
  check = lambda do |want, input, *opts|
    got = pp.call(input, *opts)
    abort "#{input}\nexpected #{want.inspect}, got #{got.inspect}" unless got == want
  end

  check.call("int x;\nint y;", "i\\\nnt/**/x; // hidden\\\n also hidden\nint y;")
  check.call(%q{u8"/* hi */" 1'000 0x1p-2 a::b}, %q{u8"/* hi */" 1'000 0x1p-2 a::b})
  check.call("int value;", "# 42 \"src.c\" 2\nint value;", "-x", "cpp-output")
  pp.call("int a;\n /* broken", bad: /:2:2: error: .*comment/)
  pp.call("\"missing", bad: /:1:1: error: .*literal/)

end
