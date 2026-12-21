// EXPECT-OK

def two(): return 2
def match(n:int): return switch n:
    case (two()): "first"
    case 2..4: "second"
    default: "missing"

assert match(2) == "first"
assert match(3) == "second"
assert match(5) == "missing"
