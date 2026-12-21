// EXPECT-OK

abstract struct Shape
struct Packed : Shape
    y:int<8>
    text:string
    x:int<8>
struct Plain : Shape
    text:string
    x:int

def read(s:Shape) -> int:
    switch s:
        case Packed: return s.x
        case Plain:
            // Keep the argument's lifetime independent of inlining at the call site.
            if s.x < 0: return read(s)
            return s.x

let text = string(rnd(1))
let refs = reference_count(text)
var sum = 0
for(4) i:
    sum += read(Packed { i, text, if i == 1: continue else: i })
    sum += read(Plain { text, if i == 2: break else: i })
assert sum == 2
assert reference_count(text) == refs
