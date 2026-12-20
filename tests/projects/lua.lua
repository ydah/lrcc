local values = {}
for i = 1, 10000 do values[i] = i * i end
table.sort(values, function(a, b) return a > b end)
assert(values[9999] == 4)
assert(string.format("%d", math.floor(math.sqrt(values[1]))) == "10000")
assert(load("return 6 * 7")() == 42)
assert(string.unpack("<i4", string.pack("<i4", -42)) == -42)
