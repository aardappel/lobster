// EXPECT-OK

def check(a:string?, b:string?, c:string?) -> int:
    var n = 0
    if a and (b and c): n += a.length + b.length + c.length
    if not (a == nil or b == nil): n += a.length + b.length
    if (a and b) != nil: n += a.length + b.length
    if not (a and b): return n
    return n + a.length + b.length

assert check("a", "b", "c") == 9
assert check("a", "b", nil) == 6
assert check("a", nil, "c") == 0
