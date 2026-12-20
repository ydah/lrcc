# Compare preprocessed text. Preserve token boundaries and whitespace inside literals.
def tokens(path)
  File.binread(path).scan(%r{
    (?:u8?|U|L)?"(?:[^"\\]|\\.)*" | (?:u8?|U|L)?'(?:[^'\\]|\\.)*' |
    // [^\n]* | /\* .*? \*/ |
    (?:\d|\.\d)(?:[eEpP][+-]|[\w'.])* | [a-zA-Z_\x80-\xff][\w\x80-\xff]* |
    %:%: | \#\# | <<= | >>= | \.\.\. | -> | \+\+ | -- | << | >> |
    [!+*/%&|^>=<-]= | && | \|\| | :: | <: | :> | <% | %> | %: | \S
  }mnx).reject { |s| s.start_with?("//", "/*") }
end

def compare_tokens(left, right)
  a, b = tokens(left), tokens(right)
  return if a == b
  i = (0...[a.size, b.size].max).find { |j| a[j] != b[j] }
  abort "Token #{i + 1} differs\n#{left}: #{a[i, 8].inspect}\n#{right}: #{b[i, 8].inspect}"
end

if $PROGRAM_NAME == __FILE__
  abort "usage: ruby tools/cmp_tokens.rb reference.i actual.i" unless ARGV.size == 2
  compare_tokens(*ARGV)
end
